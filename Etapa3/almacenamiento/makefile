CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pthread

FS_OBJ = FileSystem.o Inventario.o
FS_H = Formatos.h FileSystem.h Inventario.h

TARGETS = mkfs agregar_bodega extraer_bodega borrar_bodega listar_fs dump_fs

all: $(TARGETS)

%.o: %.cc $(FS_H)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

$(TARGETS): %: %.o $(FS_OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^

clean:
	rm -f $(TARGETS) *.o

.PHONY: all clean
