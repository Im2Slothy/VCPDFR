#pragma once

namespace services
{
enum class Role { Police, Ems, Fire };

// A response shift is separate from the existing police assignment and save.
class Shift
{
public:
  bool begin(Role requested, bool policeOnDuty)
  {
    if (policeOnDuty || active() || requested == Role::Police)
      return false;
    role_ = requested;
    return true;
  }

  void end() { role_ = Role::Police; }
  bool active() const { return role_ != Role::Police; }
  Role role() const { return role_; }

private:
  Role role_ = Role::Police;
};
} // namespace services
