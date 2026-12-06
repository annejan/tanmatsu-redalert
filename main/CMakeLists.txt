idf_component_register(
	SRCS
		"main.c"
		"usb_mouse.c"
		"network.c"
	PRIV_REQUIRES
		esp_lcd
		fatfs
		nvs_flash
		badge-bsp
		pax-gfx
		vanillaconquer
		badge_hid
		usb
		tanmatsu-wifi
		esp_netif
		esp_timer
	INCLUDE_DIRS
		"."
)

idf_build_set_property(COMPILE_OPTIONS "-Wno-error=unused-variable" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-Wno-error=unused-const-variable" APPEND)
