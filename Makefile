CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -MMD -MP \
           -march=native -O3 -pipe -fno-plt -fexceptions \
           -Wp,-D_FORTIFY_SOURCE=3 -D_GLIBCXX_ASSERTIONS \
           -Wformat -Werror=format-security \
           -fstack-clash-protection -fstack-protector-strong -fcf-protection \
           -flto=auto -ffat-lto-objects \
           -Isrc -I/usr/include/mysql++ -I/usr/include/mysql

LDFLAGS = -march=native -flto=auto \
          -Wl,-O1,--sort-common,--as-needed,-z,relro,-z,now,-z,pack-relative-relocs \
          -lmysqlpp

SRC_DIR = src
OBJ_DIR = obj
TARGET = campus_ebike

SRCS = $(SRC_DIR)/main.cpp \
       $(SRC_DIR)/Settings.cpp \
       $(SRC_DIR)/UI.cpp \
       $(SRC_DIR)/Database.cpp \
       $(SRC_DIR)/Util.cpp \
       $(SRC_DIR)/Query.cpp \
       $(SRC_DIR)/Report.cpp \
       $(SRC_DIR)/UserManagement.cpp \
       $(SRC_DIR)/RentalManagement.cpp \
       $(SRC_DIR)/bike/Bike.cpp \
       $(SRC_DIR)/bike/BikeCatalog.cpp \
       $(SRC_DIR)/bike/BikeMaintenance.cpp

OBJS = $(SRCS:$(SRC_DIR)/%.cpp=$(OBJ_DIR)/%.o)
DEPS = $(OBJS:.o=.d)

all: $(TARGET)

-include $(DEPS)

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
