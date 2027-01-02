add_executable(cgb_cpu_test cpu_test.cpp)
target_link_libraries(cgb_cpu_test PRIVATE corvus_cgb)
add_test(NAME cgb_cpu COMMAND cgb_cpu_test)

add_executable(cgb_memory_test memory_test.cpp)
target_link_libraries(cgb_memory_test PRIVATE corvus_cgb)
add_test(NAME cgb_memory COMMAND cgb_memory_test)

add_executable(cgb_timer_test timer_test.cpp)
target_link_libraries(cgb_timer_test PRIVATE corvus_cgb)
add_test(NAME cgb_timer COMMAND cgb_timer_test)

add_executable(cgb_dma_test dma_test.cpp)
target_link_libraries(cgb_dma_test PRIVATE corvus_cgb)
add_test(NAME cgb_dma COMMAND cgb_dma_test)

add_executable(cgb_palette_test palette_test.cpp)
target_link_libraries(cgb_palette_test PRIVATE corvus_cgb)
add_test(NAME cgb_palette COMMAND cgb_palette_test)

add_executable(cgb_ppu_test ppu_test.cpp)
target_link_libraries(cgb_ppu_test PRIVATE corvus_cgb)
add_test(NAME cgb_ppu COMMAND cgb_ppu_test)

add_executable(cgb_render_test render_test.cpp)
target_link_libraries(cgb_render_test PRIVATE corvus_cgb)
add_test(NAME cgb_render COMMAND cgb_render_test)

add_executable(cgb_sprite_test sprite_test.cpp)
target_link_libraries(cgb_sprite_test PRIVATE corvus_cgb)
add_test(NAME cgb_sprite COMMAND cgb_sprite_test)

add_executable(cgb_ppu_timing_test ppu_timing_test.cpp)
target_link_libraries(cgb_ppu_timing_test PRIVATE corvus_cgb)
add_test(NAME cgb_ppu_timing COMMAND cgb_ppu_timing_test)

add_executable(cgb_fifo_test fifo_test.cpp)
target_link_libraries(cgb_fifo_test PRIVATE corvus_cgb)
add_test(NAME cgb_fifo COMMAND cgb_fifo_test)

add_executable(cgb_obj_fifo_test obj_fifo_test.cpp)
target_link_libraries(cgb_obj_fifo_test PRIVATE corvus_cgb)
add_test(NAME cgb_obj_fifo COMMAND cgb_obj_fifo_test)

add_executable(cgb_integration_test integration_test.cpp)
target_link_libraries(cgb_integration_test PRIVATE corvus_cgb)
add_test(NAME cgb_integration COMMAND cgb_integration_test)

add_executable(cgb_apu_test apu_test.cpp)
target_link_libraries(cgb_apu_test PRIVATE corvus_cgb)
add_test(NAME cgb_apu COMMAND cgb_apu_test)

add_executable(cgb_wave_test wave_test.cpp)
target_link_libraries(cgb_wave_test PRIVATE corvus_cgb)
add_test(NAME cgb_wave COMMAND cgb_wave_test)

add_executable(cgb_noise_test noise_test.cpp)
target_link_libraries(cgb_noise_test PRIVATE corvus_cgb)
add_test(NAME cgb_noise COMMAND cgb_noise_test)

add_executable(cgb_mixer_test mixer_test.cpp)
target_link_libraries(cgb_mixer_test PRIVATE corvus_cgb)
add_test(NAME cgb_mixer COMMAND cgb_mixer_test)

add_executable(cgb_hpf_test hpf_test.cpp)
target_link_libraries(cgb_hpf_test PRIVATE corvus_cgb)
add_test(NAME cgb_hpf COMMAND cgb_hpf_test)

add_executable(cgb_sampler_test sampler_test.cpp)
target_link_libraries(cgb_sampler_test PRIVATE corvus_cgb)
add_test(NAME cgb_sampler COMMAND cgb_sampler_test)

add_executable(cgb_cartridge_test cartridge_test.cpp)
target_link_libraries(cgb_cartridge_test PRIVATE corvus_cgb)
add_test(NAME cgb_cartridge COMMAND cgb_cartridge_test)

add_executable(cgb_mbc1_test mbc1_test.cpp)
target_link_libraries(cgb_mbc1_test PRIVATE corvus_cgb)
add_test(NAME cgb_mbc1 COMMAND cgb_mbc1_test)

add_executable(cgb_mbc2_test mbc2_test.cpp)
target_link_libraries(cgb_mbc2_test PRIVATE corvus_cgb)
add_test(NAME cgb_mbc2 COMMAND cgb_mbc2_test)

add_executable(cgb_mbc3_test mbc3_test.cpp)
target_link_libraries(cgb_mbc3_test PRIVATE corvus_cgb)
add_test(NAME cgb_mbc3 COMMAND cgb_mbc3_test)

add_executable(cgb_rtc_test rtc_test.cpp)
target_link_libraries(cgb_rtc_test PRIVATE corvus_cgb)
add_test(NAME cgb_rtc COMMAND cgb_rtc_test)

add_executable(cgb_mbc5_test mbc5_test.cpp)
target_link_libraries(cgb_mbc5_test PRIVATE corvus_cgb)
add_test(NAME cgb_mbc5 COMMAND cgb_mbc5_test)

add_executable(cgb_rumble_test rumble_test.cpp)
target_link_libraries(cgb_rumble_test PRIVATE corvus_cgb)
add_test(NAME cgb_rumble COMMAND cgb_rumble_test)

add_executable(cgb_battery_test battery_test.cpp)
target_link_libraries(cgb_battery_test PRIVATE corvus_cgb)
add_test(NAME cgb_battery COMMAND cgb_battery_test)

add_executable(cgb_rtc_battery_test rtc_battery_test.cpp)
target_link_libraries(cgb_rtc_battery_test PRIVATE corvus_cgb)
add_test(NAME cgb_rtc_battery COMMAND cgb_rtc_battery_test)

add_executable(cgb_boot_test boot_test.cpp)
target_link_libraries(cgb_boot_test PRIVATE corvus_cgb)
add_test(NAME cgb_boot COMMAND cgb_boot_test)

add_executable(cgb_cpu_state_test cpu_state_test.cpp)
target_link_libraries(cgb_cpu_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_cpu_state COMMAND cgb_cpu_state_test)

add_executable(cgb_memory_state_test memory_state_test.cpp)
target_link_libraries(cgb_memory_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_memory_state COMMAND cgb_memory_state_test)

add_executable(cgb_cartridge_state_test cartridge_state_test.cpp)
target_link_libraries(cgb_cartridge_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_cartridge_state COMMAND cgb_cartridge_state_test)

add_executable(cgb_clock_state_test clock_state_test.cpp)
target_link_libraries(cgb_clock_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_clock_state COMMAND cgb_clock_state_test)

add_executable(cgb_dma_state_test dma_state_test.cpp)
target_link_libraries(cgb_dma_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_dma_state COMMAND cgb_dma_state_test)

add_executable(cgb_joypad_state_test joypad_state_test.cpp)
target_link_libraries(cgb_joypad_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_joypad_state COMMAND cgb_joypad_state_test)

add_executable(cgb_lcd_palette_state_test lcd_palette_state_test.cpp)
target_link_libraries(cgb_lcd_palette_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_lcd_palette_state COMMAND cgb_lcd_palette_state_test)

add_executable(cgb_bg_fetcher_state_test bg_fetcher_state_test.cpp)
target_link_libraries(cgb_bg_fetcher_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_bg_fetcher_state COMMAND cgb_bg_fetcher_state_test)

add_executable(cgb_obj_fetcher_state_test obj_fetcher_state_test.cpp)
target_link_libraries(cgb_obj_fetcher_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_obj_fetcher_state COMMAND cgb_obj_fetcher_state_test)

add_executable(cgb_renderer_state_test renderer_state_test.cpp)
target_link_libraries(cgb_renderer_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_renderer_state COMMAND cgb_renderer_state_test)

add_executable(cgb_ppu_state_test ppu_state_test.cpp)
target_link_libraries(cgb_ppu_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_ppu_state COMMAND cgb_ppu_state_test)

add_executable(cgb_pulse_state_test pulse_state_test.cpp)
target_link_libraries(cgb_pulse_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_pulse_state COMMAND cgb_pulse_state_test)

add_executable(cgb_wave_state_test wave_state_test.cpp)
target_link_libraries(cgb_wave_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_wave_state COMMAND cgb_wave_state_test)

add_executable(cgb_noise_state_test noise_state_test.cpp)
target_link_libraries(cgb_noise_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_noise_state COMMAND cgb_noise_state_test)

add_executable(cgb_apu_digital_state_test apu_digital_state_test.cpp)
target_link_libraries(cgb_apu_digital_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_apu_digital_state COMMAND cgb_apu_digital_state_test)

add_executable(cgb_hpf_state_test hpf_state_test.cpp)
target_link_libraries(cgb_hpf_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_hpf_state COMMAND cgb_hpf_state_test)

add_executable(cgb_sampler_state_test sampler_state_test.cpp)
target_link_libraries(cgb_sampler_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_sampler_state COMMAND cgb_sampler_state_test)

add_executable(cgb_apu_state_test apu_state_test.cpp)
target_link_libraries(cgb_apu_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_apu_state COMMAND cgb_apu_state_test)

add_executable(cgb_bus_state_test bus_state_test.cpp)
target_link_libraries(cgb_bus_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_bus_state COMMAND cgb_bus_state_test)

add_executable(cgb_machine_state_test machine_state_test.cpp)
target_link_libraries(cgb_machine_state_test PRIVATE corvus_cgb)
add_test(NAME cgb_machine_state COMMAND cgb_machine_state_test)

add_executable(cgb_serial_test serial_test.cpp)
target_link_libraries(cgb_serial_test PRIVATE corvus_cgb)
add_test(NAME cgb_serial COMMAND cgb_serial_test)

add_executable(cgb_cpu_interrupt_test cpu_interrupt_test.cpp)
target_link_libraries(cgb_cpu_interrupt_test PRIVATE corvus_cgb)
add_test(NAME cgb_cpu_interrupt COMMAND cgb_cpu_interrupt_test)
