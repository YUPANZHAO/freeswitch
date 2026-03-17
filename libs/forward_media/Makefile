DEBUG = -g
CXXFLAGS = -std=c++11

all: libforward_media.a libforward_media.so test

libforward_media.so: forward-c-api.h forward-c-api.cc forward-media.h forward-media.cc forward-sdp.h
	g++ -fPIC -shared ${CXXFLAGS} ${DEBUG} $^ -o $@ -lpthread -luv

libforward_media.a: forward-c-api.o forward-media.o
	ar rcs $@ $^
	rm -f $^

forward-c-api.o: forward-c-api.cc forward-c-api.h forward-sdp.h
	g++ ${CXXFLAGS} ${DEBUG} -c $< -o $@

forward-media.o: forward-media.cc forward-media.h
	g++ ${CXXFLAGS} ${DEBUG} -c $< -o $@

test: main.cpp libforward_media.so
	g++ ${CXXFLAGS} ${DEBUG} $< -o $@ -L. -lforward_media -Wl,-rpath=.

.PHONY: clean install

clean:
	- rm -f libforward_media.a libforward_media.so forward-c-api.o forward-media.o test

install:
	- cp libforward_media.a libforward_media.so /usr/local/lib
	- cp forward-c-api.h /usr/local/include