#pragma once

#include "kernel.hpp"

extern "C" void runtime_init();
extern "C" void* malloc(__SIZE_TYPE__ size) noexcept;
extern "C" void free(void* pointer) noexcept;
extern "C" void* realloc(void* pointer, __SIZE_TYPE__ size) noexcept;

void show_runtime(GJTecOS& terminal);
