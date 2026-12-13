#pragma once

#include "ata_disk.hpp"

class FileSystem {
public:
  static constexpr unsigned int max_entries = 32;
  static constexpr unsigned int name_capacity = 24;
  static constexpr unsigned int text_capacity = 1024;

private:
  template<unsigned int Capacity>
  struct DiskEntry {
    int parent;
    uint32_t directory;
    char name[name_capacity];
    char text[Capacity];
  };

  using Entry = DiskEntry<text_capacity>;
  Entry entries[max_entries]{};
  unsigned int count = 0;
  int current = 0;

  // Keep two snapshots so an interrupted write leaves the previous tree intact.
  static constexpr uint32_t snapshot_version = 2;
  static constexpr unsigned int legacy_sectors = 7;
  static constexpr unsigned int snapshot_sectors =
      (16 + sizeof(entries) + AtaDisk::sector_size - 1) / AtaDisk::sector_size;

  template<unsigned int Capacity, unsigned int Sectors>
  struct DiskSnapshot {
    uint32_t version;
    uint32_t generation;
    uint32_t entry_count;
    uint32_t checksum;
    DiskEntry<Capacity> tree[max_entries];
    uint8_t padding[Sectors * AtaDisk::sector_size - 16 - sizeof(tree)];
  };

  using Snapshot = DiskSnapshot<text_capacity, snapshot_sectors>;
  using LegacySnapshot = DiskSnapshot<64, legacy_sectors>;
  static_assert(sizeof(LegacySnapshot) == legacy_sectors * AtaDisk::sector_size);
  static_assert(sizeof(Snapshot) == snapshot_sectors * AtaDisk::sector_size);

  Snapshot snapshot{};
  uint32_t generation = 0;
  int active_slot = -1;
  bool persistent = false;

  static uint32_t slot_start(int slot) {
    return 1 + 2 * legacy_sectors + slot * snapshot_sectors;
  }

  template<typename Image>
  static uint32_t checksum(const Image& data) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&data);
    uint32_t hash = 2166136261u;
    for (unsigned int i = 0; i < sizeof(data); ++i) {
      if (i < 12 || i >= 16) {
        hash = (hash ^ bytes[i]) * 16777619u;
      }
    }
    return hash;
  }

  static bool terminated(const char* value, unsigned int capacity) {
    for (unsigned int i = 0; i < capacity; ++i) {
      if (value[i] == '\0') {
        return true;
      }
    }
    return false;
  }

  template<typename Image>
  static bool valid_snapshot(const Image& snapshot, uint32_t version) {
    if (snapshot.version != version || snapshot.entry_count < 3 ||
        snapshot.entry_count > max_entries || snapshot.checksum != checksum(snapshot)) {
      return false;
    }
    for (unsigned int i = 0; i < snapshot.entry_count; ++i) {
      const auto& entry = snapshot.tree[i];
      if (!terminated(entry.name, name_capacity) || !valid_name(entry.name) ||
          !terminated(entry.text, sizeof(entry.text)) || entry.directory > 1) {
        return false;
      }
      if (i == 0) {
        if (entry.parent != -1 || !entry.directory) {
          return false;
        }
      } else if (entry.parent < 0 || entry.parent >= static_cast<int>(i) ||
                 !snapshot.tree[entry.parent].directory) {
        return false;
      }
    }
    return true;
  }

  bool load_disk() {
    uint8_t sector[AtaDisk::sector_size];
    constexpr char signature[] = "GJTECFS1";
    if (!AtaDisk::read(0, sector)) {
      return false;
    }
    for (unsigned int i = 0; i < sizeof(signature); ++i) {
      if (sector[i] != static_cast<uint8_t>(signature[i])) {
        return false;
      }
    }

    bool blank = true;
    for (int slot = 0; slot < 2; ++slot) {
      load_slot(snapshot, snapshot_version, slot_start(slot), slot, blank);
    }
    if (active_slot >= 0 || !blank) {
      return active_slot >= 0;
    }

    // Import the old format in memory. Save future edits in separate sectors.
    LegacySnapshot legacy;
    for (int slot = 0; slot < 2; ++slot) {
      load_slot(legacy, 1, 1 + slot * legacy_sectors, slot, blank);
    }
    const bool loaded = active_slot >= 0;
    active_slot = -1;
    return blank || loaded;
  }

  template<typename Image>
  void load_slot(Image& data, uint32_t version, uint32_t start, int slot, bool& blank) {
    auto* bytes = reinterpret_cast<uint8_t*>(&data);
    if (!AtaDisk::read(start, bytes)) {
      blank = false;
      return;
    }
    if (data.version == 0 && data.generation == 0 &&
        data.entry_count == 0 && data.checksum == 0) {
      return;
    }
    blank = false;
    for (unsigned int i = 1; i < sizeof(data) / AtaDisk::sector_size; ++i) {
      if (!AtaDisk::read(start + i, bytes + i * AtaDisk::sector_size)) {
        return;
      }
    }
    const uint32_t distance = data.generation - generation;
    if (!valid_snapshot(data, version) ||
        (active_slot >= 0 && (distance == 0 || distance >= 0x80000000u))) {
      return;
    }

    active_slot = slot;
    generation = data.generation;
    count = data.entry_count;
    for (unsigned int i = 0; i < count; ++i) {
      entries[i].parent = data.tree[i].parent;
      entries[i].directory = data.tree[i].directory;
      copy(entries[i].name, name_capacity, data.tree[i].name);
      copy(entries[i].text, text_capacity, data.tree[i].text);
    }
  }

  bool save() {
    if (!persistent) {
      return true;
    }
    const int slot = active_slot == 0 ? 1 : 0;
    snapshot.version = snapshot_version;
    snapshot.generation = generation + 1;
    snapshot.entry_count = count;
    for (unsigned int i = 0; i < max_entries; ++i) {
      snapshot.tree[i] = entries[i];
    }
    snapshot.checksum = checksum(snapshot);
    const auto* bytes = reinterpret_cast<const uint8_t*>(&snapshot);
    for (unsigned int i = 1; i < snapshot_sectors; ++i) {
      if (!AtaDisk::write(slot_start(slot) + i, bytes + i * AtaDisk::sector_size)) {
        return false;
      }
    }
    if (!AtaDisk::flush() || !AtaDisk::write(slot_start(slot), bytes) || !AtaDisk::flush()) {
      return false;
    }
    active_slot = slot;
    generation = snapshot.generation;
    return true;
  }

  static bool copy(char* destination, unsigned int capacity, const char* source) {
    unsigned int length = 0;
    while (source[length] != '\0') {
      if (++length == capacity) {
        return false;
      }
    }
    for (unsigned int i = 0; i <= length; ++i) {
      destination[i] = source[i];
    }
    return true;
  }

  int find_in(int parent, const char* name) const {
    for (unsigned int i = 1; i < count; ++i) {
      if (entries[i].parent != parent) {
        continue;
      }
      unsigned int n = 0;
      while (name[n] != '\0' && name[n] == entries[i].name[n]) {
        ++n;
      }
      if (name[n] == entries[i].name[n]) {
        return i;
      }
    }
    return -1;
  }

  int find(const char* name) const {
    return find_in(current, name);
  }

  // A missing final component may identify a new name in an existing directory.
  int resolve_path(const char* path, char* new_name = nullptr) const {
    bool root_prefix = *path == '/';
    int index = root_prefix ? 0 : current;
    while (*path == '/') {
      ++path;
    }
    while (*path) {
      char name[name_capacity];
      unsigned int length = 0;
      while (*path && *path != '/') {
        if (length == name_capacity - 1) {
          return -1;
        }
        name[length++] = *path++;
      }
      name[length] = '\0';
      const bool slash = *path == '/';
      while (*path == '/') {
        ++path;
      }
      const bool root_alias = root_prefix && length == 4 &&
          name[0] == 'r' && name[1] == 'a' && name[2] == 'i' && name[3] == 'z';
      if (length == 2 && name[0] == '.' && name[1] == '.') {
        index = index == 0 ? 0 : entries[index].parent;
      } else if (!root_alias && !(length == 1 && name[0] == '.')) {
        const int child = find_in(index, name);
        if (child < 0) {
          if (new_name && !slash && valid_name(name)) {
            copy(new_name, name_capacity, name);
            return index;
          }
          return -1;
        }
        index = child;
      }
      root_prefix = false;
      if (slash && !entries[index].directory) {
        return -1;
      }
    }
    return index;
  }

  const char* copy_tree(int source, int parent, const char* name) {
    const unsigned int previous_count = count;
    int copies[max_entries]{};
    for (unsigned int i = source; i < previous_count; ++i) {
      const bool is_root = i == static_cast<unsigned int>(source);
      if (!is_root && !copies[entries[i].parent]) {
        continue;
      }
      if (count == max_entries) {
        count = previous_count;
        return "Espaco insuficiente para copiar.\n";
      }
      copies[i] = count;
      entries[count] = entries[i];
      entries[count].parent = is_root ? parent : copies[entries[i].parent];
      ++count;
    }
    copy(entries[previous_count].name, name_capacity, name);
    if (!save()) {
      count = previous_count;
      return "Falha ao salvar no disco.\n";
    }
    return "";
  }

  const char* move_tree(int source, int parent, const char* name) {
    Entry previous[max_entries];
    for (unsigned int i = 0; i < count; ++i) {
      previous[i] = entries[i];
    }

    // Keep parents ahead of their children in the on-disk format.
    int indices[max_entries]{};
    unsigned int next = 1;
    while (next < count) {
      for (unsigned int i = 1; i < count; ++i) {
        const int old_parent = i == static_cast<unsigned int>(source) ? parent : previous[i].parent;
        if (indices[i] || (old_parent != 0 && !indices[old_parent])) {
          continue;
        }
        indices[i] = next;
        entries[next] = previous[i];
        entries[next].parent = indices[old_parent];
        ++next;
      }
    }
    copy(entries[indices[source]].name, name_capacity, name);
    if (!save()) {
      for (unsigned int i = 0; i < count; ++i) {
        entries[i] = previous[i];
      }
      return "Falha ao salvar no disco.\n";
    }
    current = indices[current];
    return "";
  }

  void print_path(GJTecOS& terminal, int index) const {
    if (entries[index].parent >= 0) {
      print_path(terminal, entries[index].parent);
    }
    terminal.printf("/");
    terminal.printf(entries[index].name);
  }

  const char* add(const char* name, bool directory, const char* text) {
    if (count == max_entries) {
      return "Diretorio virtual cheio.\n";
    }
    Entry& entry = entries[count];
    if (!copy(entry.name, name_capacity, name)) {
      return "Nome longo demais (maximo de 23 caracteres).\n";
    }
    if (!copy(entry.text, text_capacity, text)) {
      return "Texto longo demais.\n";
    }
    entry.parent = current;
    entry.directory = directory;
    ++count;
    if (!save()) {
      --count;
      return "Falha ao salvar no disco.\n";
    }
    return "";
  }

  static bool valid_name(const char* name) {
    if (*name == '\0' || *name == '.') {
      return false;
    }
    for (; *name != '\0'; ++name) {
      if (*name <= ' ' || *name > '~' || *name == '/') {
        return false;
      }
    }
    return true;
  }

public:
  FileSystem() {
    add("raiz", true, "");
    entries[0].parent = -1;
    add("arquivos", true, "");
    add("programas", true, "");
    persistent = load_disk();
  }

  bool has_disk() const {
    return persistent;
  }

  const char* transfer(const char* from, const char* to, bool move) {
    const int source = resolve_path(from);
    if (source <= 0) {
      return source == 0 ? "A raiz nao pode ser copiada ou movida.\n" : "Origem inexistente.\n";
    }
    char name[name_capacity]{};
    const int parent = resolve_path(to, name);
    if (parent < 0) {
      return "Caminho de destino invalido.\n";
    }
    if (*name == '\0') {
      if (!entries[parent].directory) {
        return "Ja existe uma entrada no destino.\n";
      }
      copy(name, name_capacity, entries[source].name);
    }
    for (int ancestor = parent; ancestor != 0; ancestor = entries[ancestor].parent) {
      if (ancestor == source) {
        return "O destino fica dentro da origem.\n";
      }
    }
    if (find_in(parent, name) >= 0) {
      return "Ja existe uma entrada no destino.\n";
    }
    return move ? move_tree(source, parent, name) : copy_tree(source, parent, name);
  }

  void pwd(GJTecOS& terminal) const {
    print_path(terminal, current);
    terminal.printf("\n");
  }

  void print_file_path(GJTecOS& terminal, const char* name) const {
    print_path(terminal, current);
    terminal.printf("/");
    terminal.printf(name);
    terminal.printf("\n");
  }

  template<typename Visitor>
  void visit_current_directory(Visitor visit) const {
    for (unsigned int i = 1; i < count; ++i) {
      if (entries[i].parent == current) {
        visit(entries[i].name, entries[i].directory != 0);
      }
    }
  }

  void list(GJTecOS& terminal) const {
    bool empty = true;
    visit_current_directory([&](const char* name, bool directory) {
      terminal.printf(name);
      terminal.printf(directory ? "/\n" : "\n");
      empty = false;
    });
    if (empty) {
      terminal.printf("Diretorio vazio.\n");
    }
  }

  const char* change_directory(const char* name) {
    if (name[0] == '/' && name[1] == '\0') {
      current = 0;
      return "";
    }
    if (name[0] == '.' && name[1] == '.' && name[2] == '\0') {
      if (current != 0) {
        current = entries[current].parent;
      }
      return "";
    }
    const int index = find(name);
    if (index < 0 || !entries[index].directory) {
      return "Diretorio inexistente.\n";
    }
    current = index;
    return "";
  }

  const char* make_directory(const char* name) {
    if (!valid_name(name)) {
      return "Nome invalido.\n";
    }
    if (find(name) >= 0) {
      return "Ja existe uma entrada com esse nome.\n";
    }
    return add(name, true, "");
  }

  const char* open_text(const char* name, char (&text)[text_capacity]) const {
    if (!persistent) {
      return "Disco indisponivel. Inicie com ./iniciar.sh.\n";
    }
    if (!valid_name(name) || !terminated(name, name_capacity)) {
      return "Nome invalido (maximo de 23 caracteres).\n";
    }
    const int index = find(name);
    if (index >= 0 && entries[index].directory) {
      return "O nome pertence a um diretorio.\n";
    }
    copy(text, text_capacity, index >= 0 ? entries[index].text : "");
    return "";
  }

  static bool accepts_name(const char* name) {
    return terminated(name, name_capacity) && valid_name(name);
  }

  bool directory_exists(const char* name) const {
    const int index = find(name);
    return index >= 0 && entries[index].directory;
  }

  const char* file_text(const char* name) const {
    const int index = find(name);
    return index >= 0 && !entries[index].directory ? entries[index].text : nullptr;
  }

  const char* read_program(const char* name, char (&text)[text_capacity]) const {
    const char* content = file_text(name);
    if (!content) {
      return "Arquivo inexistente.\n";
    }
    copy(text, text_capacity, content);
    return "";
  }

  const char* save_example(const char* name, const char* text) {
    if (!persistent) {
      return "Disco indisponivel. Inicie com ./iniciar.sh.\n";
    }
    if (!valid_name(name)) {
      return "Nome invalido.\n";
    }
    if (find(name) >= 0) {
      return "Ja existe uma entrada com esse nome.\n";
    }
    return add(name, false, text);
  }

  const char* install_default_program(const char* name, const char* program) {
    return find(name) < 0 ? add(name, false, program) : "";
  }

  const char* write(const char* name, const char* text) {
    if (!persistent) {
      return "Disco indisponivel. Nenhum arquivo foi salvo.\n";
    }
    if (!valid_name(name)) {
      return "Nome invalido.\n";
    }
    const int index = find(name);
    if (index < 0) {
      return add(name, false, text);
    }
    if (entries[index].directory) {
      return "O nome pertence a um diretorio.\n";
    }
    char previous[text_capacity];
    copy(previous, text_capacity, entries[index].text);
    if (!copy(entries[index].text, text_capacity, text)) {
      return "Texto longo demais.\n";
    }
    if (!save()) {
      copy(entries[index].text, text_capacity, previous);
      return "Falha ao salvar no disco.\n";
    }
    return "";
  }

  const char* touch(const char* name) {
    if (!persistent) {
      return "Disco indisponivel. Nenhum arquivo foi salvo.\n";
    }
    if (!valid_name(name)) {
      return "Nome invalido.\n";
    }
    const int index = find(name);
    if (index < 0) {
      return add(name, false, "");
    }
    return entries[index].directory ? "O nome pertence a um diretorio.\n" : "";
  }

  const char* remove_file(const char* name) {
    if (!persistent) {
      return "Disco indisponivel. Nenhum arquivo foi removido.\n";
    }
    const int index = find(name);
    if (index < 0) {
      return "Arquivo inexistente.\n";
    }
    if (entries[index].directory) {
      return "rm aceita apenas arquivos.\n";
    }

    const Entry removed = entries[index];
    --count;
    // Entries refer to parent directories by index in the compact table.
    for (unsigned int i = index; i < count; ++i) {
      entries[i] = entries[i + 1];
      if (entries[i].parent > index) {
        --entries[i].parent;
      }
    }
    entries[count] = Entry{};

    if (!save()) {
      for (unsigned int i = count; i > static_cast<unsigned int>(index); --i) {
        entries[i] = entries[i - 1];
        if (entries[i].parent >= index) {
          ++entries[i].parent;
        }
      }
      entries[index] = removed;
      ++count;
      return "Falha ao salvar no disco.\n";
    }
    if (current > index) {
      --current;
    }
    return "";
  }

  void read(GJTecOS& terminal, const char* name) const {
    const int index = find(name);
    if (index < 0 || entries[index].directory) {
      terminal.printf("Arquivo inexistente.\n");
      return;
    }
    terminal.printf(entries[index].text);
    terminal.printf("\n");
  }
};
