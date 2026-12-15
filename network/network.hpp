#pragma once

class GJTecOS;

namespace Network {

void initialize(GJTecOS& terminal);
void poll();
void print_info(GJTecOS& terminal);
void print_routes(GJTecOS& terminal);
void lookup_host(GJTecOS& terminal, const char* host);
void print_netstat(GJTecOS& terminal);
void ping(GJTecOS& terminal, const char* host);
void web(GJTecOS& terminal, const char* url);

}
