#pragma once
#include <cstdint>
extern "C" {
uint64_t skf_state_size();
int skf_state_init(void*);
void skf_bind(void*);
void skf_boot_empty();
void skf_stop();
uint32_t skf_editor(const uint8_t*,uint32_t,uint8_t*,uint32_t);
uint32_t skf_selected();
int skf_follow_sound(const uint8_t*,uint32_t,const uint8_t*);
void skf_daw_mode(int);
int skf_capture_live();
uint32_t skf_flash_size();
int skf_boot_flash(const uint8_t*,uint32_t);
int skf_copy_flash(uint8_t*,uint32_t);
int skf_restore_object(uint32_t,const uint8_t*,uint32_t);
void skf_render(float*,float*,uint32_t);
void skf_render_stems(float*,float*,float**,uint32_t);
uint32_t skf_midi(uint32_t,uint32_t,uint32_t);
uint32_t skf_playing();
void skf_test_play_button(int);
}
