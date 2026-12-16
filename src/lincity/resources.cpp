/* ---------------------------------------------------------------------- *
 * src/lincity/resources.cpp
 * This file is part of Lincity-NG.
 *
 * Copyright (C) 2022-2024 David Bears <dbear4q@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
** ---------------------------------------------------------------------- */

#include "resources.hpp"

std::map<std::string, ResourceGroup *> ResourceGroup::resMap;

// Own each registered resource group for the lifetime of the process.
// Declare this after resMap so its destructors can safely erase the raw views.
namespace {
std::map<std::string, std::unique_ptr<ResourceGroup>> ownedGroups;
}
ResourceGroup& ResourceGroup::ensure(const std::string& tag) {
    auto found=ownedGroups.find(tag);
    if(found != ownedGroups.end()) return *found->second;
    auto group=std::unique_ptr<ResourceGroup>(new ResourceGroup(tag));
    auto* result=group.get();
    ownedGroups.emplace(tag,std::move(group));
    return *result;
}
