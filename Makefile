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
       $(SRC_DIR)/util/Terminal.cpp \
       $(SRC_DIR)/util/SelectMenu.cpp \
       $(SRC_DIR)/util/Paginate.cpp \
       $(SRC_DIR)/query/UserQuery.cpp \
       $(SRC_DIR)/query/ModelQuery.cpp \
       $(SRC_DIR)/query/BikeQuery.cpp \
       $(SRC_DIR)/query/RepairQuery.cpp \
       $(SRC_DIR)/query/RentalQuery.cpp \
       $(SRC_DIR)/query/ReportQuery.cpp \
       $(SRC_DIR)/Report.cpp \
       $(SRC_DIR)/bike/BikeMenu.cpp \
       $(SRC_DIR)/bike/ViewSelectBike.cpp \
       $(SRC_DIR)/bike/AddBike.cpp \
       $(SRC_DIR)/bike/ChargeBike.cpp \
       $(SRC_DIR)/bike/RepairBike.cpp \
       $(SRC_DIR)/bike/ViewSelectModel.cpp \
       $(SRC_DIR)/bike/AddModel.cpp \
       $(SRC_DIR)/bike/ViewSelectLocation.cpp \
       $(SRC_DIR)/bike/AddLocation.cpp \
       $(SRC_DIR)/user/UserMenu.cpp \
       $(SRC_DIR)/user/ViewSelectUser.cpp \
       $(SRC_DIR)/user/AddUser.cpp \
       $(SRC_DIR)/user/Profile.cpp \
       $(SRC_DIR)/rental/RentBike.cpp \
       $(SRC_DIR)/rental/ActiveRental.cpp \
       $(SRC_DIR)/rental/RentalHistory.cpp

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
