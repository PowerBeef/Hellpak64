S=ares
V=$(S)/ares/n64/vulkan/parallel-rdp
OPT=-O2 -march=native -DNDEBUG -DCORE_N64 -DPROFILE_PERFORMANCE -DVULKAN -DSLJIT_HAVE_CONFIG_PRE=1 -DSLJIT_HAVE_CONFIG_POST=1
INC=-I$(S) -I$(S)/nall -I$(S)/ares -I$(S)/thirdparty -I$(V)/parallel-rdp -I$(V)/volk -I$(V)/vulkan -I$(V)/vulkan-headers/include -I$(V)/util
CXXFLAGS=$(OPT) $(INC) -std=c++20 -pthread -fno-strict-aliasing
CFLAGS=$(OPT) $(INC) -fno-strict-aliasing
CS=$(S)/libco/libco.c $(S)/thirdparty/sljit/sljit_src/sljitLir.c $(V)/volk/volk.c
CXXS=base.cpp $(S)/nall/nall/nall.cpp $(S)/ares/ares/memory/fixed-allocator.cpp $(S)/ares/n64/n64.cpp $(S)/ares/component/processor/sm5k/sm5k.cpp $(S)/thirdparty/sljitAllocator.cpp $(shell awk '/^  vulkan.*\.cpp$$/ {print "ares/ares/n64/"$$1}' $(S)/ares/n64/CMakeLists.txt)
OBJ=$(addprefix obj/,$(CXXS:%.cpp=%.o)) $(addprefix obj/,$(CS:%.c=%.o))
all: runner
core: $(OBJ)
runner: $(OBJ) obj/runner.o
	$(CXX) -o $@ $^ -pthread -ldl -lz
base.cpp: $(S)/ares/ares/ares.cpp.in
	sed -e '/resource\/resource.cpp/d' -e 's/@ARES_NAME@/ares/' -e 's/@ARES_VERSION@/148/' $< >$@
obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@
obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
# Keep the official v148 cartridge identification logic. The CLI supplies file I/O.
obj/runner.o: detect.inc
detect.inc: $(S)/mia/medium/nintendo-64.cpp
	sed -n '6,9p;11,85p;153,$$p' $< >$@
