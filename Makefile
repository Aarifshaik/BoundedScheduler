CXX = g++
CXXFLAGS = -std=c++17 -Wall -pthread -I./src

# Platform-specific flags
ifeq ($(OS),Windows_NT)
    LDFLAGS = -lws2_32
else
    LDFLAGS =
endif

SRC_SCHEDULER = src/ThreadPoolScheduler.cpp
SRC_UI = src/SchedulerUIServer.cpp
OBJ_SCHEDULER = $(SRC_SCHEDULER:.cpp=.o)
OBJ_UI = $(SRC_UI:.cpp=.o)

all: scheduler

scheduler: main.cpp $(OBJ_SCHEDULER) $(OBJ_UI)
	$(CXX) $(CXXFLAGS) -o scheduler main.cpp $(OBJ_SCHEDULER) $(OBJ_UI) $(LDFLAGS)

$(OBJ_SCHEDULER): $(SRC_SCHEDULER) src/ThreadPoolScheduler.h src/Task.h
	$(CXX) $(CXXFLAGS) -c $(SRC_SCHEDULER) -o $(OBJ_SCHEDULER)

$(OBJ_UI): $(SRC_UI) src/SchedulerUIServer.h src/ThreadPoolScheduler.h src/Task.h
	$(CXX) $(CXXFLAGS) -c $(SRC_UI) -o $(OBJ_UI)

clean:
	rm -f scheduler $(OBJ_SCHEDULER) $(OBJ_UI)
	ifeq ($(OS),Windows_NT)
		del /Q scheduler.exe 2>nul || true
	endif

.PHONY: all clean
