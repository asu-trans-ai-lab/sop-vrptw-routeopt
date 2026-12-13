#!/bin/bash
# Route lists for the explainer instances (25 customers, without cuts), with the settings of the reported runs,
# and the order in which the DP tries each customer's routes. Then: python3 explainer/build_explainer.py
# Usage (Linux or WSL, from the repository root): bash explainer/make_lists.sh
set -e
source "$(dirname "${BASH_SOURCE[0]}")/../env.sh"
cd "$PKG"
[ -x ours/bin/route_list ] || make -C ours
g++ -O2 -std=c++17 -o explainer/sort_order explainer/sort_order.cpp
for I in R112 R102 R110 R209 RC101 R211; do
  ours/bin/route_list data/n25/$I.txt 25 inputs/root_lp/n25/$I.txt explainer/lists/$I.txt \
      --ng 12 --max-labels 40000000 --time-limit 600 > /dev/null 2>&1
  explainer/sort_order explainer/lists/$I.txt > explainer/lists/$I.order
  echo "$I: $(grep -c '^col' explainer/lists/$I.txt) routes"
done
