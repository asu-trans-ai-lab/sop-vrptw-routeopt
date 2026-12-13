# SOP's C++ tools. Always build on the machine that runs them (-march=native).
#   route_list          every elementary route with reduced cost <= UB - L, from a root LP without cuts
#   route_list_cutsng   the same from a root LP with rank-1 cuts (route reduced costs pay the cut duals)
#   route_item_dp       the cumulative-service cover DP over a list (no LP, no tree)
CXX ?= g++
CXXFLAGS ?= -O3 -march=native -std=c++17
all: bin/route_list bin/route_list_cutsng bin/route_item_dp
bin/route_list: src/route_list.cpp
	mkdir -p bin && $(CXX) $(CXXFLAGS) -o $@ $<
bin/route_list_cutsng: src/route_list_cutsng.cpp
	mkdir -p bin && $(CXX) $(CXXFLAGS) -o $@ $<
bin/route_item_dp: src/route_item_dp.cpp
	mkdir -p bin && $(CXX) $(CXXFLAGS) -o $@ $<
clean:
	rm -f bin/route_list bin/route_list_cutsng bin/route_item_dp
