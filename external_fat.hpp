#pragma once

#include "ata_disk.hpp"

class ExternalFat {
  static constexpr unsigned int sector_size = AtaDisk::sector_size;
  static constexpr unsigned int max_directory_sectors = 8192;
  enum class Type { fat12, fat16, fat32 };

  struct Entry {
    uint32_t cluster;
    uint32_t size;
    bool directory;
  };

  uint64_t volume_start = 0;
  uint32_t fat_start = 0;
  uint32_t fat_sectors = 0;
  uint32_t root_start = 0;
  uint32_t root_sectors = 0;
  uint32_t data_start = 0;
  uint32_t cluster_count = 0;
  uint32_t root_cluster = 0;
  unsigned int sectors_per_cluster = 0;
  Type type = Type::fat12;

  static uint32_t little16(const uint8_t* data) {
    return data[0] | (static_cast<uint32_t>(data[1]) << 8);
  }

  static uint32_t little32(const uint8_t* data) {
    return little16(data) | (little16(data + 2) << 16);
  }

  static uint64_t little64(const uint8_t* data) {
    return little32(data) | (static_cast<uint64_t>(little32(data + 4)) << 32);
  }

  static bool signature(const uint8_t* sector) {
    return sector[510] == 0x55 && sector[511] == 0xaa;
  }

  static bool matches(const uint8_t* bytes, const char* text, unsigned int length) {
    for (unsigned int i = 0; i < length; ++i) {
      if (bytes[i] != static_cast<uint8_t>(text[i])) {
        return false;
      }
    }
    return true;
  }

  bool configure(const uint8_t* boot, uint64_t start, uint64_t partition_size) {
    if (!signature(boot) || (boot[0] != 0xeb && boot[0] != 0xe9) ||
        little16(boot + 11) != sector_size || boot[21] < 0xf0) {
      return false;
    }

    const uint32_t cluster_sectors = boot[13];
    const uint32_t reserved = little16(boot + 14);
    const uint32_t fats = boot[16];
    const uint32_t root_entries = little16(boot + 17);
    const uint32_t small_total = little16(boot + 19);
    const uint32_t total = small_total ? small_total : little32(boot + 32);
    const uint32_t small_fat = little16(boot + 22);
    const uint32_t sectors_per_fat = small_fat ? small_fat : little32(boot + 36);
    if (cluster_sectors == 0 || cluster_sectors > 128 ||
        (cluster_sectors & (cluster_sectors - 1)) || reserved == 0 ||
        fats == 0 || fats > 2 || sectors_per_fat == 0 || total > partition_size ||
        start + total > (1ull << 48)) {
      return false;
    }

    const uint32_t fixed_root = (root_entries * 32 + sector_size - 1) / sector_size;
    const uint64_t root = reserved + static_cast<uint64_t>(fats) * sectors_per_fat;
    const uint64_t data = root + fixed_root;
    if (data >= total) {
      return false;
    }

    const uint32_t clusters = (total - data) / cluster_sectors;
    const Type detected = clusters < 4085 ? Type::fat12 : (clusters < 65525 ? Type::fat16 : Type::fat32);
    const unsigned int entry_bits = detected == Type::fat32 ? 32 : (detected == Type::fat16 ? 16 : 12);
    const uint64_t available_entries = static_cast<uint64_t>(sectors_per_fat) * sector_size * 8 / entry_bits;
    if (clusters == 0 || clusters >= 0x0ffffff5u || available_entries < clusters + 2) {
      return false;
    }

    uint32_t root_first_cluster = 0;
    uint32_t active_fat = 0;
    if (detected == Type::fat32) {
      root_first_cluster = little32(boot + 44) & 0x0fffffffu;
      const uint32_t flags = little16(boot + 40);
      if (flags & 0x80) {
        active_fat = flags & 0x0f;
      }
      if (small_fat != 0 || root_entries != 0 || root_first_cluster < 2 ||
          root_first_cluster >= clusters + 2 || active_fat >= fats) {
        return false;
      }
    } else if (fixed_root == 0 || small_fat == 0) {
      return false;
    }

    volume_start = start;
    type = detected;
    sectors_per_cluster = cluster_sectors;
    fat_start = reserved + active_fat * sectors_per_fat;
    fat_sectors = sectors_per_fat;
    root_start = root;
    root_sectors = fixed_root;
    data_start = data;
    cluster_count = clusters;
    root_cluster = root_first_cluster;
    return true;
  }

  bool probe(uint64_t start, uint64_t sectors) {
    uint8_t sector[sector_size];
    return sectors != 0 && AtaDisk::read_external(start, sector) && configure(sector, start, sectors);
  }

  bool probe_gpt() {
    uint8_t sector[sector_size];
    if (!AtaDisk::read_external(1, sector) || !matches(sector, "EFI PART", 8)) {
      return false;
    }
    const uint64_t first = little64(sector + 72);
    const uint32_t entries = little32(sector + 80);
    const uint32_t size = little32(sector + 84);
    if (first < 2 || first >= (1ull << 48) || size < 128 || (size & (size - 1))) {
      return false;
    }
    uint64_t cached_sector = 0;
    for (uint32_t i = 0; i < entries && i < 128; ++i) {
      const uint64_t offset = static_cast<uint64_t>(i) * size;
      const uint64_t lba = first + offset / sector_size;
      if (lba != cached_sector) {
        if (!AtaDisk::read_external(lba, sector)) {
          return false;
        }
        cached_sector = lba;
      }
      const uint8_t* entry = sector + offset % sector_size;
      unsigned int type_byte = 0;
      while (type_byte < 16 && entry[type_byte] == 0) {
        ++type_byte;
      }
      if (type_byte == 16) {
        continue;
      }
      const uint64_t start = little64(entry + 32);
      const uint64_t end = little64(entry + 40);
      if (start != 0 && end >= start && end < (1ull << 48) && probe(start, end - start + 1)) {
        return true;
      }
    }
    return false;
  }

  bool valid_cluster(uint32_t cluster) const {
    const uint32_t reserved = type == Type::fat32 ? 0x0ffffff0 : (type == Type::fat16 ? 0xfff0 : 0xff0);
    return cluster >= 2 && cluster < cluster_count + 2 && cluster < reserved;
  }

  uint32_t cluster_sector(uint32_t cluster) const {
    return data_start + (cluster - 2) * sectors_per_cluster;
  }

  bool read(uint32_t relative, uint8_t* buffer) const {
    return AtaDisk::read_external(volume_start + relative, buffer);
  }

  // Zero means end of chain; one means a damaged chain or a disk read error.
  uint32_t next_cluster(uint32_t cluster) const {
    const uint64_t offset = type == Type::fat12 ? cluster + cluster / 2
        : static_cast<uint64_t>(cluster) * (type == Type::fat16 ? 2 : 4);
    const uint32_t sector = offset / sector_size;
    const unsigned int index = offset % sector_size;
    uint8_t buffer[sector_size];
    if (sector >= fat_sectors || !read(fat_start + sector, buffer)) {
      return 1;
    }

    uint32_t next;
    uint32_t end;
    if (type == Type::fat32) {
      next = little32(buffer + index) & 0x0fffffffu;
      end = 0x0ffffff8u;
    } else if (type == Type::fat16) {
      next = little16(buffer + index);
      end = 0xfff8u;
    } else {
      const uint32_t low = buffer[index];
      uint32_t high;
      if (index + 1 == sector_size) {
        if (sector + 1 >= fat_sectors || !read(fat_start + sector + 1, buffer)) {
          return 1;
        }
        high = buffer[0];
      } else {
        high = buffer[index + 1];
      }
      next = low | (high << 8);
      next = cluster & 1 ? next >> 4 : next & 0xfff;
      end = 0xff8;
    }
    if (next >= end) {
      return 0;
    }
    return valid_cluster(next) ? next : 1;
  }

  static char fold(char character) {
    return character >= 'A' && character <= 'Z' ? character + ('a' - 'A') : character;
  }

  static bool same_name(const char* name, const char* component, unsigned int length) {
    for (unsigned int i = 0; i < length; ++i) {
      if (name[i] == '\0' || fold(name[i]) != fold(component[i])) {
        return false;
      }
    }
    return name[length] == '\0';
  }

  static void short_name(const uint8_t* slot, char (&name)[13]) {
    unsigned int length = 0;
    for (unsigned int i = 0; i < 8 && slot[i] != ' '; ++i) {
      name[length++] = static_cast<char>(slot[i]);
    }
    if (slot[8] != ' ') {
      name[length++] = '.';
      for (unsigned int i = 8; i < 11 && slot[i] != ' '; ++i) {
        name[length++] = static_cast<char>(slot[i]);
      }
    }
    name[length] = '\0';
  }

  struct LongName {
    char text[261];
    unsigned int expected = 0;
    uint8_t checksum = 0;
    bool ascii = false;

    void add(const uint8_t* slot) {
      const unsigned int ordinal = slot[0] & 0x1f;
      if (slot[0] & 0x40) {
        expected = ordinal <= 20 ? ordinal : 0;
        checksum = slot[13];
        ascii = true;
        for (char& character : text) {
          character = '\0';
        }
      }
      if (expected == 0 || ordinal != expected || checksum != slot[13] ||
          slot[12] != 0 || little16(slot + 26) != 0) {
        expected = 0;
        ascii = false;
        return;
      }
      constexpr unsigned int offsets[] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
      for (unsigned int i = 0; i < 13; ++i) {
        const uint32_t character = little16(slot + offsets[i]);
        if (character >= ' ' && character <= '~' && character != '/') {
          text[(ordinal - 1) * 13 + i] = static_cast<char>(character);
        } else if (character != 0 && character != 0xffff) {
          ascii = false;
        }
      }
      --expected;
    }

    bool valid_for(const uint8_t* slot) const {
      if (!ascii || expected != 0 || text[0] == '\0') {
        return false;
      }
      uint8_t short_checksum = 0;
      for (unsigned int i = 0; i < 11; ++i) {
        short_checksum = ((short_checksum >> 1) | (short_checksum << 7)) + slot[i];
      }
      return short_checksum == checksum;
    }
  };

  template<typename Visitor>
  bool visit_directory(uint32_t cluster, Visitor visit) const {
    LongName long_name;
    const bool fixed = cluster == 0 && type != Type::fat32;
    uint32_t examined = 0;
    do {
      if (!fixed && !valid_cluster(cluster)) {
        return false;
      }
      const uint32_t first = fixed ? root_start : cluster_sector(cluster);
      const uint32_t sectors = fixed ? root_sectors : sectors_per_cluster;
      for (uint32_t i = 0; i < sectors; ++i) {
        uint8_t buffer[sector_size];
        if (++examined > max_directory_sectors || !read(first + i, buffer)) {
          return false;
        }
        for (unsigned int offset = 0; offset < sector_size; offset += 32) {
          const auto* slot = buffer + offset;
          if (slot[0] == 0) {
            return true;
          }
          if (slot[0] == 0xe5) {
            long_name.ascii = false;
            continue;
          }
          if (slot[11] == 0x0f) {
            long_name.add(slot);
            continue;
          }
          if (!(slot[11] & 0x08) && slot[0] != '.') {
            char alias[13];
            short_name(slot, alias);
            const uint32_t high = type == Type::fat32 ? little16(slot + 20) & 0x0fff : 0;
            const Entry entry{(high << 16) | little16(slot + 26), little32(slot + 28), (slot[11] & 0x10) != 0};
            if (!visit(long_name.valid_for(slot) ? long_name.text : alias, alias, entry)) {
              return true;
            }
          }
          long_name.ascii = false;
        }
      }
      if (fixed) {
        return true;
      }
      cluster = next_cluster(cluster);
    } while (cluster != 0);
    return true;
  }

  bool resolve(const char* path, Entry& result) const {
    result = {root_cluster, 0, true};
    while (*path != '\0') {
      if (*path == '/') {
        if (!result.directory) {
          return false;
        }
        ++path;
        continue;
      }
      if (!result.directory) {
        return false;
      }
      const char* start = path;
      while (*path != '\0' && *path != '/') {
        ++path;
      }
      const unsigned int length = path - start;
      if (length == 1 && *start == '.') {
        continue;
      }
      bool found = false;
      const bool readable = visit_directory(result.cluster, [&](const char* name, const char* alias, Entry entry) {
        if (same_name(name, start, length) || same_name(alias, start, length)) {
          result = entry;
          found = true;
          return false;
        }
        return true;
      });
      if (!readable || !found) {
        return false;
      }
    }
    return true;
  }

  class Pager {
    GJTecOS& terminal;
    unsigned int row = 0;
    unsigned int column = 0;

  public:
    explicit Pager(GJTecOS& terminal) : terminal(terminal) {
      terminal.put_char('\n');
    }

    bool put(char character) {
      terminal.put_char(character);
      if (character != '\n' && ++column < 80) {
        return true;
      }
      column = 0;
      if (++row < 20) {
        return true;
      }
      terminal.printf("Enter continua | Esc encerra a leitura");
      for (;;) {
        const int key = terminal.read_key(false);
        if (key == '\n' || key == GJTecOS::Escape) {
          terminal.put_char('\n');
          row = 0;
          return key == '\n';
        }
      }
    }
  };

public:
  const char* mount() {
    uint8_t sector[sector_size];
    if (!AtaDisk::read_external(0, sector)) {
      return "Sem volume externo. Use ./iniciar.sh com uma pasta ou imagem.\n";
    }
    if (configure(sector, 0, 1ull << 48)) {
      return "";
    }
    if (signature(sector)) {
      for (unsigned int i = 0; i < 4; ++i) {
        const uint8_t* partition = sector + 446 + i * 16;
        if (partition[4] == 0xee) {
          if (probe_gpt()) {
            return "";
          }
        } else if (partition[4] != 0 && little32(partition + 8) != 0 &&
                   probe(little32(partition + 8), little32(partition + 12))) {
          return "";
        }
      }
    }
    return "FAT nao encontrado. Para NTFS e outros formatos, compartilhe a pasta montada no Linux.\n";
  }

  void list(GJTecOS& terminal, const char* path) const {
    Entry directory;
    if (!resolve(path, directory) || !directory.directory) {
      terminal.printf("Pasta externa inexistente ou ilegivel.\n");
      return;
    }
    Pager pager(terminal);
    bool empty = true;
    const bool readable = visit_directory(directory.cluster, [&](const char* name, const char*, Entry entry) {
      empty = false;
      for (; *name != '\0'; ++name) {
        if (!pager.put(*name)) {
          return false;
        }
      }
      if (entry.directory && !pager.put('/')) {
        return false;
      }
      return pager.put('\n');
    });
    if (!readable) {
      terminal.printf("Erro ao percorrer a pasta externa.\n");
    } else if (empty) {
      terminal.printf("Pasta vazia.\n");
    }
  }

  void show_file(GJTecOS& terminal, const char* path) const {
    Entry entry;
    if (!resolve(path, entry) || entry.directory) {
      terminal.printf("Arquivo externo inexistente ou ilegivel.\n");
      return;
    }

    Pager pager(terminal);
    uint32_t remaining = entry.size;
    uint32_t cluster = entry.cluster;
    uint32_t clusters_read = 0;
    while (remaining > 0) {
      if (++clusters_read > cluster_count || !valid_cluster(cluster)) {
        terminal.printf("\nCadeia FAT invalida ou arquivo incompleto.\n");
        return;
      }
      const uint32_t first = cluster_sector(cluster);
      for (unsigned int i = 0; i < sectors_per_cluster && remaining > 0; ++i) {
        uint8_t buffer[sector_size];
        if (!read(first + i, buffer)) {
          terminal.printf("\nErro ao ler o arquivo externo.\n");
          return;
        }
        const unsigned int count = remaining < sector_size ? remaining : sector_size;
        for (unsigned int offset = 0; offset < count; ++offset) {
          const uint8_t character = buffer[offset];
          if (character == '\r') {
            continue;
          }
          if (character == '\t') {
            if (!pager.put(' ')) {
              return;
            }
          } else if (!pager.put(character == '\n' || (character >= ' ' && character <= '~') ? character : '.')) {
            return;
          }
        }
        remaining -= count;
      }
      if (remaining > 0) {
        cluster = next_cluster(cluster);
      }
    }
    terminal.put_char('\n');
  }
};
