#pragma once
#include <Arduino.h>

struct Product {
    char name[25];
    uint32_t cents;
    uint8_t category;
    uint16_t track;
};

constexpr Product Products[] = {
    {"Manzana", 100, 0, 21}, {"Platano", 200, 0, 22}, {"Fresa", 200, 0, 23},
    {"Zumo", 200, 0, 33},
    {"Pan", 100, 1, 24}, {"Croissant", 200, 1, 25}, {"Galletas", 300, 1, 26},
    {"Leche", 200, 2, 27}, {"Queso", 300, 2, 28}, {"Yogur", 100, 2, 29},
    {"Cereales", 300, 3, 30}, {"Arroz", 200, 3, 31}, {"Pasta", 200, 3, 32},
    {"Cafe", 300, 3, 34}
};

constexpr size_t BuiltinCount = sizeof(Products) / sizeof(Products[0]);
constexpr size_t CatalogCapacity = 32;
