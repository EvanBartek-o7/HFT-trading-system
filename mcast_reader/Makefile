CXX = clang++
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2
OBJS = mcast.o md_parser.o plo.o 

mcast: $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o mcast

mcast.o: mcast.cpp md_parser.hpp
	$(CXX) $(CXXFLAGS) -c mcast.cpp

md_parser.o: md_parser.cpp md_parser.hpp
	$(CXX) $(CXXFLAGS) -c md_parser.cpp

plo.o: plo.cpp 
	$(CXX) $(CXXFLAGS) -c plo.cpp

clean:
	rm -f mcast *.o

