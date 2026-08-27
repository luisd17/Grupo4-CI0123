CXX = g++
CXXFLAGS = -std=c++17 -Wall -I../comun
LDFLAGS = -lssl -lcrypto

COMUN = ../comun
SRCS = Client.cc $(COMUN)/Socket.cc $(COMUN)/VSocket.cc $(COMUN)/SSLSocket.cc
OBJS = $(SRCS:.cc=.o)
TARGET = Client

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.cc
	$(CXX) $(CXXFLAGS) -c $< -o $@

test: $(TARGET)
	./pruebas.sh

clean:
	rm -f $(TARGET) $(OBJS) $(COMUN)/*.o resultados.txt

.PHONY: all clean test