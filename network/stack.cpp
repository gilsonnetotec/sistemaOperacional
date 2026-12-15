#include "network.hpp"

#include "kernel.hpp"
#include "packet_filter.hpp"
#include "rtl8139.hpp"

extern "C" {
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/etharp.h"
#include "lwip/inet_chksum.h"
#include "lwip/init.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/priv/tcp_priv.h"
#include "lwip/prot/ip4.h"
#include "lwip/raw.h"
#include "lwip/sys.h"
#include "lwip/timeouts.h"
#include "lwip/udp.h"
#include "lwip/apps/http_client.h"
#include "lwip/altcp_tls.h"
#include "lwip/prot/icmp.h"
#include "netif/ethernet.h"
}

#include <stddef.h>
#include <stdint.h>

extern "C" {
extern const unsigned char gjtec_ca_bundle_start[];
extern const unsigned char gjtec_ca_bundle_end[];
bool network_entropy_ready();
bool network_clock_initialize();
}

namespace Network {
namespace {

constexpr size_t ethernet_frame_capacity = 1536;
constexpr size_t max_host_length = 128;
constexpr size_t max_path_length = 768;
constexpr size_t max_body_preview = 768;
constexpr uint32_t dhcp_wait_ms = 20000;
constexpr uint32_t ping_wait_ms = 5000;

struct netif interface{};
PacketFilter firewall;
uint8_t hardware_address[6]{};
uint8_t tx_frame[ethernet_frame_capacity]{};
bool stack_ready = false;
bool adapter_ready = false;
bool dhcp_started = false;
unsigned int dropped_ingress = 0;
unsigned int dropped_egress = 0;

void print_unsigned(GJTecOS& terminal, unsigned int value) {
  char digits[10];
  unsigned int count = 0;
  do {
    digits[count++] = static_cast<char>('0' + value % 10);
    value /= 10;
  } while (value != 0);
  while (count != 0) {
    terminal.put_char(digits[--count]);
  }
}

void print_ipv4(GJTecOS& terminal, const ip4_addr_t* address) {
  print_unsigned(terminal, ip4_addr1(address));
  terminal.put_char('.');
  print_unsigned(terminal, ip4_addr2(address));
  terminal.put_char('.');
  print_unsigned(terminal, ip4_addr3(address));
  terminal.put_char('.');
  print_unsigned(terminal, ip4_addr4(address));
}

void print_mac(GJTecOS& terminal, const uint8_t* address) {
  static constexpr char hex[] = "0123456789abcdef";
  for (unsigned int i = 0; i < 6; ++i) {
    if (i != 0) {
      terminal.put_char(':');
    }
    terminal.put_char(hex[address[i] >> 4]);
    terminal.put_char(hex[address[i] & 0x0f]);
  }
}

void print_tcp_endpoint(GJTecOS& terminal, const ip_addr_t* address,
                        uint16_t port) {
  print_ipv4(terminal, ip_2_ip4(address));
  terminal.put_char(':');
  print_unsigned(terminal, port);
}

const char* tcp_state_name(enum tcp_state state) {
  switch (state) {
    case CLOSED: return "CLOSED";
    case LISTEN: return "LISTEN";
    case SYN_SENT: return "SYN_SENT";
    case SYN_RCVD: return "SYN_RCVD";
    case ESTABLISHED: return "ESTABLISHED";
    case FIN_WAIT_1: return "FIN_WAIT_1";
    case FIN_WAIT_2: return "FIN_WAIT_2";
    case CLOSE_WAIT: return "CLOSE_WAIT";
    case CLOSING: return "CLOSING";
    case LAST_ACK: return "LAST_ACK";
    case TIME_WAIT: return "TIME_WAIT";
  }
  return "UNKNOWN";
}

void sync_firewall_interface() {
  const uint8_t address[4] = {
      ip4_addr1(&interface.ip_addr), ip4_addr2(&interface.ip_addr),
      ip4_addr3(&interface.ip_addr), ip4_addr4(&interface.ip_addr)};
  const uint8_t mask[4] = {
      ip4_addr1(&interface.netmask), ip4_addr2(&interface.netmask),
      ip4_addr3(&interface.netmask), ip4_addr4(&interface.netmask)};
  const uint8_t gateway[4] = {
      ip4_addr1(&interface.gw), ip4_addr2(&interface.gw),
      ip4_addr3(&interface.gw), ip4_addr4(&interface.gw)};
  firewall.set_interface(hardware_address, address, mask, gateway);
}

err_t link_output(struct netif* netif, struct pbuf* packet) {
  LWIP_UNUSED_ARG(netif);
  if (!packet || packet->tot_len < 14 ||
      packet->tot_len > sizeof(tx_frame)) {
    ++dropped_egress;
    return ERR_IF;
  }

  const u16_t length = packet->tot_len;
  if (pbuf_copy_partial(packet, tx_frame, length, 0) != length) {
    ++dropped_egress;
    return ERR_RTE;
  }
  if (firewall.evaluate(Firewall::Direction::egress, tx_frame, length,
                        sys_now()) != Firewall::Verdict::accept) {
    ++dropped_egress;
    return ERR_RTE;
  }
  return rtl8139_transmit(tx_frame, length) ? ERR_OK : ERR_IF;
}

err_t initialize_netif(struct netif* netif) {
  netif->name[0] = 'r';
  netif->name[1] = 't';
  netif->hwaddr_len = 6;
  for (unsigned int i = 0; i < sizeof(hardware_address); ++i) {
    netif->hwaddr[i] = hardware_address[i];
  }
  netif->mtu = 1500;
  netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;
  netif->output = etharp_output;
  netif->linkoutput = link_output;
  return ERR_OK;
}

void receive_frame(const uint8_t* frame, size_t length) {
  if (!stack_ready || !frame ||
      firewall.evaluate(Firewall::Direction::ingress, frame, length,
                        sys_now()) != Firewall::Verdict::accept) {
    ++dropped_ingress;
    return;
  }

  struct pbuf* packet =
      pbuf_alloc(PBUF_RAW, static_cast<u16_t>(length), PBUF_POOL);
  if (!packet) {
    ++dropped_ingress;
    return;
  }
  if (pbuf_take(packet, frame, static_cast<u16_t>(length)) != ERR_OK ||
      interface.input(packet, &interface) != ERR_OK) {
    pbuf_free(packet);
    ++dropped_ingress;
  }
}

bool dhcp_has_address() {
  return adapter_ready && dhcp_started &&
         !ip4_addr_isany_val(interface.ip_addr);
}

bool valid_host_character(char value) {
  return (value >= 'a' && value <= 'z') ||
         (value >= 'A' && value <= 'Z') ||
         (value >= '0' && value <= '9') || value == '.' || value == '-';
}

bool consume_prefix(const char*& text, const char* prefix) {
  while (*prefix != '\0') {
    if (*text == '\0' || *text != *prefix) {
      return false;
    }
    ++text;
    ++prefix;
  }
  return true;
}

struct ParsedUrl {
  char host[max_host_length]{};
  char path[max_path_length]{};
  uint16_t port = 0;
  bool tls = false;
};

bool parse_url(const char* text, ParsedUrl& result) {
  if (!text) {
    return false;
  }

  const char* cursor = text;
  const char* scheme = cursor;
  if (consume_prefix(cursor, "https://")) {
    result.tls = true;
    result.port = 443;
  } else {
    cursor = scheme;
    if (!consume_prefix(cursor, "http://")) {
      return false;
    }
    result.tls = false;
    result.port = 80;
  }

  const char* authority_end = cursor;
  while (*authority_end && *authority_end != '/' && *authority_end != '?' &&
         *authority_end != '#') {
    if (static_cast<unsigned char>(*authority_end) <= 0x20 ||
        *authority_end == '@') {
      return false;
    }
    ++authority_end;
  }

  const char* port_separator = nullptr;
  for (const char* current = cursor; current < authority_end; ++current) {
    if (*current == ':') {
      if (port_separator) {
        return false;
      }
      port_separator = current;
    } else if (!valid_host_character(*current)) {
      return false;
    }
  }
  const char* host_end = port_separator ? port_separator : authority_end;
  const size_t host_length = static_cast<size_t>(host_end - cursor);
  if (host_length == 0 || host_length >= sizeof(result.host)) {
    return false;
  }
  for (size_t i = 0; i < host_length; ++i) {
    result.host[i] = cursor[i];
  }
  result.host[host_length] = '\0';

  if (port_separator) {
    if (port_separator + 1 == authority_end) {
      return false;
    }
    unsigned int port = 0;
    for (const char* current = port_separator + 1;
         current < authority_end; ++current) {
      if (*current < '0' || *current > '9') {
        return false;
      }
      port = port * 10 + static_cast<unsigned int>(*current - '0');
      if (port > 65535) {
        return false;
      }
    }
    if (port == 0) {
      return false;
    }
    result.port = static_cast<uint16_t>(port);
  }
  if (result.port != (result.tls ? 443 : 80)) {
    return false;
  }

  const char* path = authority_end;
  if (*path == '#') {
    return false;
  }
  size_t path_length = 0;
  if (*path == '\0') {
    result.path[path_length++] = '/';
  } else if (*path == '?') {
    result.path[path_length++] = '/';
  }
  for (; *path && *path != '#'; ++path) {
    if (static_cast<unsigned char>(*path) < 0x21 ||
        static_cast<unsigned char>(*path) > 0x7e ||
        path_length + 1 >= sizeof(result.path)) {
      return false;
    }
    result.path[path_length++] = *path;
  }
  if (*path == '#') {
    return false;
  }
  if (path_length == 0) {
    result.path[path_length++] = '/';
  }
  result.path[path_length] = '\0';
  return true;
}

struct HttpResult {
  bool done = false;
  httpc_result_t result = HTTPC_RESULT_ERR_UNKNOWN;
  uint32_t status = 0;
  uint32_t content_length = 0;
  size_t preview_length = 0;
  char preview[max_body_preview]{};
};

void http_result(void* argument, httpc_result_t result,
                 u32_t content_length, u32_t status, err_t) {
  auto* state = static_cast<HttpResult*>(argument);
  state->result = result;
  state->content_length = content_length;
  state->status = status;
  state->done = true;
}

err_t http_receive(void* argument, struct altcp_pcb* connection,
                   struct pbuf* packet, err_t error) {
  auto* state = static_cast<HttpResult*>(argument);
  if (error != ERR_OK) {
    pbuf_free(packet);
    return error;
  }
  if (!packet) {
    return ERR_OK;
  }

  uint8_t buffer[96];
  u16_t offset = 0;
  while (offset < packet->tot_len) {
    const u16_t remaining = static_cast<u16_t>(packet->tot_len - offset);
    const u16_t buffer_size = static_cast<u16_t>(sizeof(buffer));
    const u16_t count = remaining < buffer_size ? remaining : buffer_size;
    const u16_t copied = pbuf_copy_partial(packet, buffer, count, offset);
    if (copied != count) {
      break;
    }
    for (u16_t i = 0; i < copied &&
         state->preview_length < sizeof(state->preview); ++i) {
      state->preview[state->preview_length++] =
          static_cast<char>(buffer[i]);
    }
    offset = static_cast<u16_t>(offset + copied);
  }
  altcp_recved(connection, packet->tot_len);
  pbuf_free(packet);
  return ERR_OK;
}

struct ResolveResult {
  bool done = false;
  bool found = false;
  ip_addr_t address{};
};

void dns_result(const char*, const ip_addr_t* address, void* argument) {
  auto* result = static_cast<ResolveResult*>(argument);
  result->found = address != nullptr;
  if (address) {
    result->address = *address;
  }
  result->done = true;
}

bool resolve_host(const char* host, ip_addr_t& address) {
  ResolveResult result{};
  const err_t error = dns_gethostbyname(host, &result.address, dns_result,
                                        &result);
  if (error == ERR_OK) {
    address = result.address;
    return true;
  }
  if (error != ERR_INPROGRESS) {
    return false;
  }
  while (!result.done) {
    poll();
    asm volatile("pause");
  }
  if (!result.found) {
    return false;
  }
  address = result.address;
  return true;
}

struct PingResult {
  ip_addr_t target{};
  uint16_t identifier = 0;
  uint16_t sequence = 0;
  bool received = false;
};

u8_t ping_receive(void* argument, struct raw_pcb*, struct pbuf* packet,
                  const ip_addr_t* source) {
  auto* state = static_cast<PingResult*>(argument);
  uint8_t header[8]{};
  const bool matches = packet && source &&
      packet->tot_len >= IP_HLEN + sizeof(header) &&
      pbuf_copy_partial(packet, header, sizeof(header), IP_HLEN) ==
          sizeof(header) &&
      header[0] == 0 && header[1] == 0 &&
      (static_cast<uint16_t>(header[4]) << 8 | header[5]) == state->identifier &&
      (static_cast<uint16_t>(header[6]) << 8 | header[7]) == state->sequence &&
      ip_addr_cmp(source, &state->target);
  if (matches) {
    state->received = true;
    pbuf_free(packet);
    return 1;
  }
  return 0;
}

uint16_t checksum(const uint8_t* bytes, size_t length) {
  uint32_t sum = 0;
  size_t offset = 0;
  while (offset + 1 < length) {
    sum += static_cast<uint16_t>((bytes[offset] << 8) | bytes[offset + 1]);
    offset += 2;
  }
  if (offset < length) {
    sum += static_cast<uint16_t>(bytes[offset] << 8);
  }
  while (sum >> 16) {
    sum = (sum & 0xffffu) + (sum >> 16);
  }
  return static_cast<uint16_t>(~sum);
}

} // namespace

void poll() {
  if (!stack_ready) {
    return;
  }
  rtl8139_poll();
  sys_check_timeouts();
  sync_firewall_interface();
}

void initialize(GJTecOS& terminal) {
  if (!stack_ready) {
    if (!network_entropy_ready()) {
      terminal.printf("Rede indisponivel: CPU sem RDRAND para aleatoriedade segura.\n");
      return;
    }
    if (time(nullptr) == static_cast<time_t>(-1)) {
      terminal.printf("Rede indisponivel: relogio RTC nao validado.\n");
      return;
    }
    if (!network_clock_initialize()) {
      terminal.printf("Rede indisponivel: falha ao inicializar relogio monotono.\n");
      return;
    }

    lwip_init();
    if (!rtl8139_initialize(receive_frame, hardware_address)) {
      terminal.printf("Rede indisponivel: dispositivo RTL8139 nao encontrado.\n");
      return;
    }
    adapter_ready = true;

    ip4_addr_t address;
    ip4_addr_t mask;
    ip4_addr_t gateway;
    IP4_ADDR(&address, 0, 0, 0, 0);
    IP4_ADDR(&mask, 0, 0, 0, 0);
    IP4_ADDR(&gateway, 0, 0, 0, 0);
    if (!netif_add(&interface, &address, &mask, &gateway, nullptr,
                   initialize_netif, ethernet_input)) {
      adapter_ready = false;
      terminal.printf("Rede indisponivel: falha ao criar interface IPv4.\n");
      return;
    }

    netif_set_default(&interface);
    netif_set_up(&interface);
    netif_set_link_up(&interface);
    stack_ready = true;
    sync_firewall_interface();
  }

  if (!dhcp_started) {
    if (dhcp_start(&interface) != ERR_OK) {
      terminal.printf("Rede: DHCP nao iniciou; trafego permanece bloqueado.\n");
      return;
    }
    dhcp_started = true;
    terminal.printf("Rede RTL8139/QEMU NAT: solicitando endereco por DHCP...\n");
  }
  if (dhcp_has_address()) {
    terminal.printf("Rede configurada por DHCP.\n");
    return;
  }

  const uint32_t start = sys_now();
  while (!dhcp_has_address() &&
         static_cast<uint32_t>(sys_now() - start) < dhcp_wait_ms) {
    poll();
    asm volatile("pause");
  }
  terminal.printf(dhcp_has_address()
                      ? "Rede configurada por DHCP. Digite rede para detalhes.\n"
                      : "DHCP sem resposta; firewall mantido em bloqueio padrao.\n");
}

void print_info(GJTecOS& terminal) {
  terminal.printf("Interface: ");
  terminal.printf(adapter_ready ? "RTL8139 (QEMU user-mode NAT)\n"
                                : "indisponivel\n");
  if (adapter_ready) {
    terminal.printf("MAC: ");
    print_mac(terminal, hardware_address);
    terminal.printf("\nMTU: ");
    print_unsigned(terminal, interface.mtu);
    terminal.put_char('\n');
  }
  terminal.printf(stack_ready
                      ? "Firewall: integrado ao caminho dos pacotes, bloqueio "
                        "por padrao e entrada stateful.\n"
                      : "Firewall: politica carregada, interface ainda nao "
                        "inicializada.\n");
  terminal.printf("Saida permitida: DHCP, DNS, ICMP echo, TCP 80/443.\n");
  terminal.printf("Pacotes descartados: entrada ");
  print_unsigned(terminal, dropped_ingress);
  terminal.printf(", saida ");
  print_unsigned(terminal, dropped_egress);
  terminal.put_char('\n');

  if (!dhcp_has_address()) {
    terminal.printf("Estado IPv4: sem endereco DHCP.\n");
    return;
  }
  terminal.printf("IPv4: ");
  print_ipv4(terminal, &interface.ip_addr);
  terminal.printf("\nMascara: ");
  print_ipv4(terminal, &interface.netmask);
  terminal.printf("\nGateway: ");
  print_ipv4(terminal, &interface.gw);
  terminal.printf("\nDNS: ");
  const ip_addr_t* dns = dns_getserver(0);
  if (dns && !ip_addr_isany(dns)) {
    print_ipv4(terminal, ip_2_ip4(dns));
  } else {
    terminal.printf("indisponivel");
  }
  terminal.put_char('\n');
}

void print_routes(GJTecOS& terminal) {
  if (!dhcp_has_address()) {
    terminal.printf("Rotas indisponiveis: rede sem endereco DHCP.\n");
    return;
  }

  ip4_addr_t network{};
  ip4_addr_get_network(&network, &interface.ip_addr, &interface.netmask);
  terminal.printf("Rotas IPv4:\n");
  terminal.printf("Rede conectada: ");
  print_ipv4(terminal, &network);
  terminal.put_char('/');
  print_ipv4(terminal, &interface.netmask);
  terminal.printf(" via RTL8139\n");
  if (ip4_addr_isany_val(interface.gw)) {
    terminal.printf("Rota padrao: indisponivel\n");
    return;
  }
  terminal.printf("Rota padrao: 0.0.0.0/0 via ");
  print_ipv4(terminal, &interface.gw);
  terminal.printf(" (RTL8139)\n");
}

void lookup_host(GJTecOS& terminal, const char* host) {
  if (!dhcp_has_address()) {
    terminal.printf("DNS indisponivel: rede sem endereco DHCP.\n");
    return;
  }

  ip_addr_t address{};
  if (!resolve_host(host, address)) {
    terminal.printf("DNS: nao foi possivel resolver ");
    terminal.printf(host);
    terminal.put_char('\n');
    return;
  }
  terminal.printf("Nome: ");
  terminal.printf(host);
  terminal.printf("\nIPv4: ");
  print_ipv4(terminal, ip_2_ip4(&address));
  terminal.put_char('\n');
}

void print_netstat(GJTecOS& terminal) {
  unsigned int active = 0;
  unsigned int waiting = 0;
  unsigned int listening = 0;

  terminal.printf("Conexoes TCP (local -> remoto, estado):\n");
  for (const tcp_pcb* pcb = tcp_active_pcbs; pcb; pcb = pcb->next) {
    print_tcp_endpoint(terminal, &pcb->local_ip, pcb->local_port);
    terminal.printf(" -> ");
    print_tcp_endpoint(terminal, &pcb->remote_ip, pcb->remote_port);
    terminal.put_char(' ');
    terminal.printf(tcp_state_name(pcb->state));
    terminal.put_char('\n');
    ++active;
  }
  for (const tcp_pcb* pcb = tcp_tw_pcbs; pcb; pcb = pcb->next) {
    print_tcp_endpoint(terminal, &pcb->local_ip, pcb->local_port);
    terminal.printf(" -> ");
    print_tcp_endpoint(terminal, &pcb->remote_ip, pcb->remote_port);
    terminal.put_char(' ');
    terminal.printf(tcp_state_name(pcb->state));
    terminal.put_char('\n');
    ++waiting;
  }
  for (const tcp_pcb_listen* pcb = tcp_listen_pcbs.listen_pcbs;
       pcb; pcb = pcb->next) {
    print_tcp_endpoint(terminal, &pcb->local_ip, pcb->local_port);
    terminal.printf(" -> * LISTEN\n");
    ++listening;
  }
  if (active == 0 && waiting == 0 && listening == 0) {
    terminal.printf("Nenhuma conexao TCP ativa.\n");
  }
  terminal.printf("Ativas: ");
  print_unsigned(terminal, active);
  terminal.printf(", TIME_WAIT: ");
  print_unsigned(terminal, waiting);
  terminal.printf(", ouvintes: ");
  print_unsigned(terminal, listening);
  terminal.put_char('\n');
  terminal.printf("Pacotes descartados: entrada ");
  print_unsigned(terminal, dropped_ingress);
  terminal.printf(", saida ");
  print_unsigned(terminal, dropped_egress);
  terminal.put_char('\n');
}

void ping(GJTecOS& terminal, const char* host) {
  if (!dhcp_has_address()) {
    terminal.printf("Ping indisponivel: rede sem endereco DHCP.\n");
    return;
  }

  ip_addr_t target{};
  if (!resolve_host(host, target)) {
    terminal.printf("Ping: nao foi possivel resolver o destino.\n");
    return;
  }

  PingResult result{};
  result.target = target;
  result.identifier = static_cast<uint16_t>(network_random());
  result.sequence = 1;
  struct raw_pcb* pcb = raw_new(IP_PROTO_ICMP);
  if (!pcb) {
    terminal.printf("Ping: memoria insuficiente.\n");
    return;
  }
  raw_recv(pcb, ping_receive, &result);

  uint8_t echo[16] = {8, 0, 0, 0, 0, 0, 0, 1,
                      'G', 'J', 'T', 'E', 'C', '-', 'O', 'S'};
  echo[4] = static_cast<uint8_t>(result.identifier >> 8);
  echo[5] = static_cast<uint8_t>(result.identifier);
  const uint16_t echo_checksum = checksum(echo, sizeof(echo));
  echo[2] = static_cast<uint8_t>(echo_checksum >> 8);
  echo[3] = static_cast<uint8_t>(echo_checksum);

  struct pbuf* packet = pbuf_alloc(PBUF_IP, sizeof(echo), PBUF_RAM);
  if (!packet) {
    raw_remove(pcb);
    terminal.printf("Ping: memoria insuficiente.\n");
    return;
  }
  if (pbuf_take(packet, echo, sizeof(echo)) != ERR_OK) {
    pbuf_free(packet);
    raw_remove(pcb);
    terminal.printf("Ping: falha ao preparar o pacote.\n");
    return;
  }
  const err_t send_error = raw_sendto(pcb, packet, &target);
  pbuf_free(packet);
  if (send_error != ERR_OK) {
    raw_remove(pcb);
    terminal.printf("Ping: pacote bloqueado ou interface indisponivel.\n");
    return;
  }

  const uint32_t start = sys_now();
  while (!result.received &&
         static_cast<uint32_t>(sys_now() - start) < ping_wait_ms) {
    poll();
    asm volatile("pause");
  }
  raw_remove(pcb);
  terminal.printf(result.received ? "Resposta ICMP recebida de "
                                  : "Tempo esgotado para ");
  print_ipv4(terminal, ip_2_ip4(&target));
  terminal.put_char('\n');
}

void web(GJTecOS& terminal, const char* text) {
  if (!dhcp_has_address()) {
    terminal.printf("Web indisponivel: rede sem endereco DHCP.\n");
    return;
  }

  ParsedUrl url{};
  if (!parse_url(text, url)) {
    terminal.printf("Uso: web <http://host/caminho|https://host/caminho> "
                    "(somente portas 80 e 443).\n");
    return;
  }

  HttpResult result{};
  httpc_connection_t settings{};
  settings.result_fn = http_result;
  struct altcp_tls_config* tls_config = nullptr;
  altcp_allocator_t tls_allocator{};
  if (url.tls) {
    const size_t ca_length =
        static_cast<size_t>(gjtec_ca_bundle_end - gjtec_ca_bundle_start);
    tls_config = altcp_tls_create_config_client(gjtec_ca_bundle_start,
                                                 ca_length);
    if (!tls_config) {
      terminal.printf("HTTPS indisponivel: TLS, entropia ou CA falhou.\n");
      return;
    }
    tls_allocator.alloc = altcp_tls_alloc;
    tls_allocator.arg = tls_config;
    settings.altcp_allocator = &tls_allocator;
    settings.tls_server_name = url.host;
  }

  httpc_state_t* connection = nullptr;
  const err_t start_error =
      httpc_get_file_dns(url.host, url.port, url.path, &settings,
                         http_receive, &result, &connection);
  if (start_error != ERR_OK) {
    if (tls_config) {
      altcp_tls_free_config(tls_config);
      altcp_tls_free_entropy();
    }
    terminal.printf("Web: nao foi possivel iniciar DNS/HTTP.\n");
    return;
  }

  terminal.printf(url.tls ? "HTTPS: conectando e validando certificado...\n"
                          : "HTTP: conectando...\n");
  while (!result.done) {
    poll();
    asm volatile("pause");
  }
  if (tls_config) {
    altcp_tls_free_config(tls_config);
    altcp_tls_free_entropy();
  }

  if (result.result != HTTPC_RESULT_OK) {
    terminal.printf("Web: transferencia falhou (codigo ");
    print_unsigned(terminal, static_cast<unsigned int>(result.result));
    terminal.printf(").\n");
    return;
  }

  terminal.printf("HTTP ");
  print_unsigned(terminal, result.status);
  terminal.printf("; bytes recebidos: ");
  print_unsigned(terminal, result.content_length);
  terminal.put_char('\n');
  for (size_t i = 0; i < result.preview_length; ++i) {
    const unsigned char character =
        static_cast<unsigned char>(result.preview[i]);
    terminal.put_char(character == '\n' || character == '\r' ||
                              character == '\t' ||
                              (character >= 0x20 && character <= 0x7e)
                          ? static_cast<char>(character)
                          : '.');
  }
  if (result.preview_length != 0) {
    terminal.put_char('\n');
  }
  if (result.content_length > result.preview_length) {
    terminal.printf("[previa limitada]\n");
  }
}

} // namespace Network
