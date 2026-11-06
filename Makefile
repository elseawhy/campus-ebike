CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2 -I/usr/include/mysql++ -I/usr/include/mysql
LDFLAGS = -lmysqlpp

SRC_DIR = src
OBJ_DIR = obj
TARGET = campus_ebike

SRCS = $(SRC_DIR)/main.cpp $(SRC_DIR)/UI.cpp $(SRC_DIR)/Database.cpp
OBJS = $(SRCS:$(SRC_DIR)/%.cpp=$(OBJ_DIR)/%.o)

all: $(TARGET)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) $(LDFLAGS) -o $@

clean:
	rm -rf $(OBJ_DIR) $(TARGET)

run: $(TARGET)
	./$(TARGET)

.PHONY: all clean run
