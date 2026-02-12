# Simple Makefile for building echo server without CMake
# Usage: make

CXX = clang++
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2
LDFLAGS = -pthread

SRCDIR = src
INCDIR = include
BUILDDIR = build

SOURCES = $(SRCDIR)/main.cpp $(SRCDIR)/tcp_server.cpp $(SRCDIR)/udp_server.cpp
TARGET = $(BUILDDIR)/ccecho

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(SOURCES)
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) -I$(INCDIR) $(SOURCES) -o $(TARGET) $(LDFLAGS)
	@echo "Build complete: $(TARGET)"

clean:
	rm -rf $(BUILDDIR)

run: $(TARGET)
	./$(TARGET)

# Debug build
debug: CXXFLAGS += -g -O0 -DDEBUG
debug: clean $(TARGET)