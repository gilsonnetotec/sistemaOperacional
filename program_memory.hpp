#pragma once

#include "kernel_runtime.hpp"

class ProgramMemory {
  static constexpr unsigned int array_limit = 16;
  static constexpr uint32_t element_limit = 32768;

  struct Array {
    uint32_t id = 0;
    uint32_t size = 0;
    uint32_t* data = nullptr;
  };

  Array arrays[array_limit];
  uint32_t next_id = 1;
  uint32_t elements = 0;

  Array* find(uint32_t id) {
    for (auto& array : arrays) {
      if (array.data && array.id == id) {
        return &array;
      }
    }
    return nullptr;
  }

public:
  ProgramMemory() = default;
  ProgramMemory(const ProgramMemory&) = delete;
  ProgramMemory& operator=(const ProgramMemory&) = delete;
  ~ProgramMemory() { reset(); }

  void reset() {
    for (auto& array : arrays) {
      free(array.data);
      array = {};
    }
    elements = 0;
    next_id = 1;
  }

  const char* allocate(uint32_t size, uint32_t& result) {
    if (size == 0 || size > element_limit - elements) {
      return "Numero de elementos fora do limite de memoria.";
    }
    for (auto& array : arrays) {
      if (!array.data) {
        auto* data = static_cast<uint32_t*>(malloc(size * sizeof(uint32_t)));
        if (!data) {
          return "Memoria dinamica indisponivel.";
        }
        for (uint32_t i = 0; i < size; ++i) {
          data[i] = 0;
        }
        result = next_id++;
        array = {result, size, data};
        elements += size;
        return "";
      }
    }
    return "Limite de vetores dinamicos atingido.";
  }

  const char* resize(uint32_t id, uint32_t size) {
    Array* array = find(id);
    if (!array) {
      return "Identificador de memoria invalido.";
    }
    if (size == 0 || size > element_limit - (elements - array->size)) {
      return "Numero de elementos fora do limite de memoria.";
    }
    auto* data = static_cast<uint32_t*>(realloc(array->data, size * sizeof(uint32_t)));
    if (!data) {
      return "Memoria dinamica indisponivel.";
    }
    for (uint32_t i = array->size; i < size; ++i) {
      data[i] = 0;
    }
    elements = elements - array->size + size;
    array->size = size;
    array->data = data;
    return "";
  }

  const char* release(uint32_t id) {
    Array* array = find(id);
    if (!array) {
      return "Identificador de memoria invalido.";
    }
    elements -= array->size;
    free(array->data);
    *array = {};
    return "";
  }

  const char* access(uint32_t id, uint32_t index, uint32_t& value, bool writing) {
    Array* array = find(id);
    if (!array) {
      return "Identificador de memoria invalido.";
    }
    if (index >= array->size) {
      return "Indice de memoria fora dos limites.";
    }
    if (writing) {
      array->data[index] = value;
    } else {
      value = array->data[index];
    }
    return "";
  }
};
