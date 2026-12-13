#!/bin/bash
# One-time setup (WSL Ubuntu 24.04 or any x86-64 Linux with glibc >= 2.39). Run from anywhere: bash setup.sh
# Needs: g++, make, python3 with pip  ->  sudo apt update && sudo apt install -y build-essential python3-pip
set -e
source "$(dirname "${BASH_SOURCE[0]}")/env.sh"
cd "$PKG"
for c in g++ make python3; do command -v $c >/dev/null || { echo "Missing $c. Run: sudo apt update && sudo apt install -y build-essential python3-pip"; exit 1; }; done
python3 -m pip --version >/dev/null 2>&1 || { echo "Missing pip. Run: sudo apt install -y python3-pip"; exit 1; }

echo "== 1. build our C++ tools"
make -B -C ours   # always build on this machine: -march=native binaries do not move between processors

if [ ! -f ro/bin_basic/cvrp_capmain ]; then
  echo "Our tools are built; the SOP side is ready (bash check_sop.sh quick)."
  echo "RouteOpt is not built in ro/ (it is not part of this repository). To rerun the RouteOpt side, build it as"
  echo "ro/README.md describes, then run bash setup.sh again."
  exit 0
fi

echo "== 2. XGBoost 2.0.0 library for RO's learned branching (one download, about 300 MB)"
if [ ! -f xgb/xgboost/lib/libxgboost.so ]; then
  mkdir -p xgb/wheel
  python3 -m pip download xgboost==2.0.0 --no-deps --only-binary=:all: --platform manylinux2014_x86_64 \
      --python-version 3.12 -d xgb/wheel
  python3 - <<'EOF'
import glob, zipfile
w = glob.glob("xgb/wheel/xgboost-2.0.0-*.whl")[0]
z = zipfile.ZipFile(w)
for n in z.namelist():
    if n.startswith("xgboost/lib/") or n.startswith("xgboost.libs/"):
        z.extract(n, "xgb")
print("extracted from", w)
EOF
  rm -rf xgb/wheel
fi
ls -la xgb/xgboost/lib/libxgboost.so xgb/xgboost.libs/

echo "== 3. check that both RO builds start (R101, 25 customers, about a second each)"
chmod +x ro/bin_basic/* ro/bin_full/* ours/bin/* *.sh 2>/dev/null || true
UB=$(awk '$1=="R101"{print $2}' data/ub_25.txt)
ok=1
for B in bin_basic bin_full; do
  if ( cd ro && ./$B/cvrp_capmain ../data/n25/R101.txt -u $UB > /tmp/sop_ro_check_$B.txt 2>&1 ) && grep -q "Nodes Explored" /tmp/sop_ro_check_$B.txt; then
    echo "RO ($B) runs: OK"
  else
    ok=0; echo "RO ($B) did not finish; last lines of /tmp/sop_ro_check_$B.txt:"; tail -3 /tmp/sop_ro_check_$B.txt
  fi
done
[ $ok = 1 ] && echo "Setup done." || echo "Setup finished with a problem: send /tmp/sop_ro_check_*.txt back."
