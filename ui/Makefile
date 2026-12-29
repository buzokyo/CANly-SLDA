# The default host target needs no Wayland development packages.
CXX ?= c++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra -Werror
WAYLAND_CFLAGS := $(shell pkg-config --cflags wayland-client 2>/dev/null)
WAYLAND_LIBS := $(shell pkg-config --libs wayland-client 2>/dev/null)
GIO_CFLAGS := $(shell pkg-config --cflags gio-2.0 2>/dev/null)
GIO_LIBS := $(shell pkg-config --libs gio-2.0 2>/dev/null)
.PHONY: all check check-monitor monitor display display-ilm clean
all: slda-mode-monitor
slda-mode-monitor: monitor.cpp key_logic.h
	$(CXX) $(CXXFLAGS) -o $@ monitor.cpp
monitor: slda-mode-monitor
test_logic: test_logic.cpp key_logic.h ui_navigation.h
	$(CXX) $(CXXFLAGS) -o $@ test_logic.cpp
test_nmea_rmc: test_nmea_rmc.cpp nmea_rmc.h
	$(CXX) $(CXXFLAGS) -o $@ test_nmea_rmc.cpp
test_vitara_assets: test_vitara_assets.cpp vitara_assets.h
	$(CXX) $(CXXFLAGS) -o $@ test_vitara_assets.cpp
test_vehicle_tilt: test_vehicle_tilt.cpp vehicle_tilt.h vitara_assets.h vitara_cache.h
	$(CXX) $(CXXFLAGS) -o $@ test_vehicle_tilt.cpp
test_inc_odometer: test_inc_odometer.cpp inc_odometer.h
	$(CXX) $(CXXFLAGS) -o $@ test_inc_odometer.cpp
test_native_font: test_native_font.cpp native_font.h
	$(CXX) $(CXXFLAGS) -o $@ test_native_font.cpp -ldl
test_autoload: test_autoload.cpp autoload.h dash_observer.h canly_stat.h ui_navigation.h usb_can_ui.h key_logic.h
	$(CXX) $(CXXFLAGS) -o $@ test_autoload.cpp -ldl
check: test_autoload test_logic test_nmea_rmc test_vitara_assets test_vehicle_tilt test_inc_odometer test_native_font
	./test_autoload
	./test_logic
	./test_nmea_rmc
	./test_vitara_assets
	./test_vehicle_tilt
	./test_inc_odometer
	./test_native_font
check-monitor: slda-mode-monitor
	./slda-mode-monitor --replay fixtures/mode-hold-events.txt
slda-mode-hello: main.cpp autoload.h dash_observer.h canly_stat.h ui_navigation.h vitara_assets.h vitara_cache.h native_font.h vehicle_tilt.h key_logic.h inc_gnss.h inc_odometer.h inc_recorder.h nmea_rmc.h
	$(CXX) $(CXXFLAGS) $(WAYLAND_CFLAGS) -o $@ main.cpp $(WAYLAND_LIBS)
display: slda-mode-hello
slda-screenbroker-probe: screenbroker_probe.cpp
	$(CXX) $(CXXFLAGS) $(GIO_CFLAGS) -o $@ screenbroker_probe.cpp $(GIO_LIBS)
slda-mode-hello-ilm: main.cpp autoload.h dash_observer.h canly_stat.h ui_navigation.h vitara_assets.h vitara_cache.h native_font.h vehicle_tilt.h key_logic.h inc_gnss.h inc_odometer.h inc_recorder.h nmea_rmc.h screenbroker_activation.h
	$(CXX) $(CXXFLAGS) -DSLDA_WITH_ILM $(WAYLAND_CFLAGS) $(GIO_CFLAGS) -o $@ main.cpp $(WAYLAND_LIBS) $(GIO_LIBS) -ldl
display-ilm: slda-mode-hello-ilm
clean:
	rm -f slda-mode-monitor slda-mode-hello slda-mode-hello-ilm slda-screenbroker-probe test_autoload test_logic test_nmea_rmc test_vitara_assets test_vehicle_tilt test_inc_odometer test_native_font

