CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -O2 -pthread
INCLUDES := -Iinclude
TARGET   := thread_pool_demo
SRCS     := src/main.cpp

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(SRCS) include/thread_pool.hpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SRCS) -o $(TARGET)

run: all
	./$(TARGET)

clean:
	rm -f $(TARGET)
