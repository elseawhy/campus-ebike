CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2 -Isrc -I/usr/include/mysql++ -I/usr/include/mysql
LDFLAGS = -lmysqlpp

SRC_DIR = src
OBJ_DIR = obj
TARGET = campus_ebike

SRCS = $(SRC_DIR)/main.cpp \
       $(SRC_DIR)/UI.cpp \
       $(SRC_DIR)/Database.cpp \
       $(SRC_DIR)/Util.cpp \
       $(SRC_DIR)/bike/BikeMenu.cpp \
       $(SRC_DIR)/bike/ViewSelectBike.cpp \
       $(SRC_DIR)/bike/AddBike.cpp \
       $(SRC_DIR)/bike/ChargeBike.cpp \
       $(SRC_DIR)/bike/RepairBike.cpp \
       $(SRC_DIR)/bike/ViewModel.cpp \
       $(SRC_DIR)/bike/AddModel.cpp

OBJS = $(SRCS:$(SRC_DIR)/%.cpp=$(OBJ_DIR)/%.o)

all: $(TARGET)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) $(LDFLAGS) -o $@

clean:
	rm -rf $(OBJ_DIR) $(TARGET)

run: $(TARGET)
	./$(TARGET)

.PHONY: all clean run
