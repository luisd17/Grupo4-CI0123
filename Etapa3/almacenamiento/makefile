CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pthread

FS_OBJ = FileSystem.o
FS_H = Formatos.h FileSystem.h

TARGETS = mkfs

all: $(TARGETS)

%.o: %.cc $(FS_H)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

$(TARGETS): %: %.o $(FS_OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^

clean:
	rm -f $(TARGETS) *.o

.PHONY: all clean
