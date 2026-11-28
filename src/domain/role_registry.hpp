#pragma once

#include "domain/models.hpp"

#include <cstdint>
#include <vector>

namespace sarp::domain
{

const std::vector<RoleTemplate> &GetAllRoleTemplates();
const RoleTemplate *FindRoleTemplate(int32_t roleId);
int64_t CalculateMaxCarryWeightG(int32_t muscleSkill, int32_t roleId);
int32_t CalculateCharacterAge(int32_t level);

} // namespace sarp::domain
