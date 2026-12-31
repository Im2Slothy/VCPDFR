#pragma once

// What has happened in the city, kept between sessions (history.cpp, historyrules.h): history.txt. The newspaper reads it.

#include "historyrules.h"

namespace history
{
void add(historyrules::Kind kind, const std::string& who, const std::string& what, const std::string& where);
const std::vector<historyrules::Event>& all();
void printed(size_t i); // it has been in the paper
int count(historyrules::Kind kind);
bool knows(const std::string& who); // they have been in it before
} // namespace history
