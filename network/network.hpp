#pragma once

class GJTecOS;

namespace Network {

void initialize(GJTecOS& terminal);
void poll();
void print_info(GJTecOS& terminal);
void ping(GJTecOS& terminal, const char* host);
void web(GJTecOS& terminal, const char* url);

}
