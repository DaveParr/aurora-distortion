CXX      = g++
CXXFLAGS = -std=c++14 -Wall -I..

DOCTEST_URL = https://raw.githubusercontent.com/doctest/doctest/master/doctest/doctest.h
DOCTEST_H   = doctest.h

all: $(DOCTEST_H) test_dsp test_controls test_leds
	./test_dsp
	./test_controls
	./test_leds

$(DOCTEST_H):
	curl -sSL $(DOCTEST_URL) -o $@

test_%: test_%.cpp $(DOCTEST_H) ../dsp.h ../controls.h ../leds.h
	$(CXX) $(CXXFLAGS) -o $@ $<

clean:
	rm -f test_dsp test_controls test_leds $(DOCTEST_H)
