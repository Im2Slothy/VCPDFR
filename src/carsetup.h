#pragma once

// The pieces you put on your patrol car, or took off it, on the go-on-duty screen: what they're called, and the picks kept in
// vcpdfr.ini for each agency's car and each unmarked one. What goes with what is in carbuild.h, the car itself is changed by
// fleet::customize.

#include "carbuild.h"
#include "core.h"

namespace carsetup
{
const carbuild::Table& table();
// The model by the name the table knows it by, "" for a car that comes as it is.
const char* model(uint64_t key);

struct Kind
{
  const char* label;
  const char* what;  // what it is, in a line
  bool lights;       // they flash
  float look;        // where it's seen best from: degrees from the nose, + on the officer's side of the car
  float orElse;      // when something's in the way there
};
const Kind& kind(int k);

// DEPT: the agency's key, "" for an unmarked car (the same one whoever you work for).
carbuild::Setup load(const core::Ini& ini, const std::string& dept, const std::string& model);
void store(core::Ini& ini, const std::string& dept, const std::string& model, const carbuild::Setup& s);
carbuild::Setup load(const std::string& dept, uint64_t modelKey);
} // namespace carsetup
