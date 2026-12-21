#pragma once
#include "walk.hpp"
namespace navigation {
struct Step {
    enum Type { Move, Face, Open, Wait } type;
    walk::Point point;
    int doors[2];
};
void bindDoors(const walk::Collision&);
bool load(FILE*, const walk::Collision&);
bool route(walk::Point from,walk::Point dest,std::vector<Step>& path);
}
