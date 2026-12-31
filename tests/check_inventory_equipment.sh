#!/usr/bin/env bash
# Runs against installed sources so the item wire, item conversion and model observer stay real.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
src=${1:-"$root/Mu-Linux/client/src"}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
  -I"$src" "$root/tests/inventory_equipment.cpp" "$src/game/item/Item_Inventory.cpp" \
  "$src/game/item/Item_Attributes.cpp" "$src/game/item/ItemOptionTable.cpp" \
  "$src/render/entity/Render_PlayerEquipment.cpp" -o "$tmp/inventory"
"$tmp/inventory"
