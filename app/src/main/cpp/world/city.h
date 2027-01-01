// The districts of Raven City around the starting street.
//
//   north   downtown: towers on a grid of streets
//   west    suburbs along a lane, and beyond the loop road a forest
//   east    warehouses, factory and container yard, and beyond them the military base
//   south   the river, a bridge and a farm
#pragma once

#include "builder.h"

namespace vern {

void addStrongpoints(Builder& b);  // what the two sides fight over
void addHelipad(Builder& b, Vec3 middle);  // painted ring and H
void addDowntown(Builder& b);
void addSuburbs(Builder& b);
void addIndustry(Builder& b);
void addMilitaryBase(Builder& b);
void addCountryside(Builder& b);

}  // namespace vern
