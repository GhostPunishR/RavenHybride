#include "corvuscore/cgb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ROM_SIZE = 0x8000, AUDIO_CAPACITY = 1024 };

static void check(int condition, const char* message) {
    if (!condition) {
        fprintf(stderr, "%s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void* allocate(size_t size) {
    void* memory = malloc(size);
    check(memory != NULL, "Allocation du test");
    return memory;
}

static void make_rom(uint8_t* rom, uint8_t type, uint8_t ram_code,
                     const uint8_t* program, size_t count) {
    memset(rom, 0, ROM_SIZE);
    rom[0x100] = 0xc3; rom[0x101] = 0x50; rom[0x102] = 0x01;
    rom[0x143] = 0x80;
    rom[0x147] = type;
    rom[0x149] = ram_code;
    uint8_t checksum = 0;
    for (unsigned i = 0x134; i <= 0x14c; ++i)
        checksum = (uint8_t)(checksum - rom[i] - 1);
    rom[0x14d] = checksum;
    memcpy(rom + 0x150, program, count);
}

static corvus_cgb_handle* open_rom(uint8_t type, uint8_t ram_code,
                                  const uint8_t* program, size_t count) {
    uint8_t* rom = allocate(ROM_SIZE);
    make_rom(rom, type, ram_code, program, count);
    corvus_cgb_handle* handle = NULL;
    check(corvus_cgb_create(rom, ROM_SIZE, &handle) == CORVUS_CGB_OK && handle, "Création C");
    memset(rom, 0xd3, ROM_SIZE);
    free(rom); // Le handle doit posséder sa propre image.
    return handle;
}

static uint8_t* save(const corvus_cgb_handle* handle, uint32_t* size) {
    *size = corvus_cgb_blob_size(handle, CORVUS_CGB_STATE);
    check(*size > 0, "Taille état");
    uint8_t* result = allocate(*size);
    check(corvus_cgb_read_blob(handle, CORVUS_CGB_STATE, result, *size) == CORVUS_CGB_OK, "Export état");
    return result;
}

static void frame(corvus_cgb_handle* handle) {
    uint32_t steps = 0;
    check(corvus_cgb_run_frame(handle, 100000, &steps) == CORVUS_CGB_OK && steps > 0, "Trame complète");
}

static void arguments(void) {
    check(corvus_cgb_abi_version() == CORVUS_CGB_ABI_VERSION, "Version ABI");
    corvus_cgb_handle* handle = NULL;
    uint8_t dummy = 0;
    check(corvus_cgb_create(NULL, ROM_SIZE, &handle) == CORVUS_CGB_INVALID_ARGUMENT && !handle,
          "Pointeur ROM nul");
    check(corvus_cgb_create(&dummy, 1, &handle) == CORVUS_CGB_INVALID_DATA && !handle,
          "Taille ROM invalide");
    check(corvus_cgb_create(&dummy, 1, NULL) == CORVUS_CGB_INVALID_ARGUMENT, "Sortie nulle");
    uint32_t count = 5;
    check(corvus_cgb_run_frame(NULL, 1, &count) == CORVUS_CGB_INVALID_ARGUMENT && count == 0,
          "Handle nul");
    check(corvus_cgb_blob_size(NULL, CORVUS_CGB_STATE) == 0, "Taille sans handle");
    check(corvus_cgb_set_buttons(NULL, 0) == CORVUS_CGB_INVALID_ARGUMENT, "Boutons sans handle");
    check(corvus_cgb_read_audio(NULL, NULL, 0, &count) == CORVUS_CGB_INVALID_ARGUMENT && count == 0,
          "Audio sans handle");
    corvus_cgb_destroy(NULL);
    uint8_t* invalid = calloc(ROM_SIZE, 1);
    check(invalid != NULL, "ROM invalide synthétique");
    check(corvus_cgb_create(invalid, ROM_SIZE, &handle) == CORVUS_CGB_INVALID_DATA && !handle,
          "En-tête ROM invalide");
    free(invalid);
}

static void replay(void) {
    // Configurer couleur BG 0 rouge et Pulse 1 stéréo, puis boucler.
    const uint8_t program[] = {
        0xaf,0xe0,0x40,0x3e,0x80,0xe0,0x68,0x3e,0x1f,0xe0,0x69,
        0xaf,0xe0,0x69,0x3e,0x91,0xe0,0x40,
        0x3e,0x77,0xe0,0x24,0x3e,0x11,0xe0,0x25,0x3e,0x80,0xe0,0x11,
        0x3e,0xf0,0xe0,0x12,0x3e,0xff,0xe0,0x13,0x3e,0x87,0xe0,0x14,
        0x3e,0x20,0xe0,0x00,0x18,0xfe
    };
    corvus_cgb_handle* a = open_rom(0, 0, program, sizeof program);
    corvus_cgb_handle* b = open_rom(0, 0, program, sizeof program);
    uint32_t steps = 9;
    uint32_t before_size;
    uint8_t* before = save(a, &before_size);
    check(corvus_cgb_run_frame(a, 0, &steps) == CORVUS_CGB_INVALID_ARGUMENT && steps == 0,
          "Budget nul");
    check(corvus_cgb_run_frame(a, CORVUS_CGB_MAX_STEPS + 1u, &steps) == CORVUS_CGB_INVALID_ARGUMENT,
          "Budget trop grand");
    check(corvus_cgb_run_frame(a, 1, NULL) == CORVUS_CGB_INVALID_ARGUMENT, "Sortie de budget nulle");
    check(corvus_cgb_run_frame(a, 1, &steps) == CORVUS_CGB_LIMIT_REACHED && steps == 1, "Limite observable");
    check(corvus_cgb_write_blob(a, CORVUS_CGB_STATE, before, before_size) == CORVUS_CGB_OK, "Retour état initial");
    free(before);
    frame(a); frame(b);
    uint16_t pixels[CORVUS_CGB_PIXELS];
    check(corvus_cgb_copy_video(a, pixels, CORVUS_CGB_PIXELS) == CORVUS_CGB_OK &&
          pixels[0] == 0x1f && pixels[CORVUS_CGB_PIXELS - 1] == 0x1f, "Image RGB555 rouge");
    pixels[0] = 0xa5;
    check(corvus_cgb_copy_video(a, pixels, CORVUS_CGB_PIXELS - 1) == CORVUS_CGB_INVALID_ARGUMENT &&
          pixels[0] == 0xa5, "Taille image refusée sans écriture");
    uint32_t size_a, size_b;
    uint8_t* saved = save(a, &size_a);
    uint8_t* other = save(b, &size_b);
    check(size_a == size_b && memcmp(saved, other, size_a) == 0, "Deux handles indépendants et déterministes");
    check(corvus_cgb_set_buttons(a, CORVUS_CGB_RIGHT | CORVUS_CGB_A) == CORVUS_CGB_OK, "Entrée");
    check(corvus_cgb_read_blob(a, CORVUS_CGB_STATE, other, size_a) == CORVUS_CGB_OK &&
          memcmp(saved, other, size_a) != 0, "Entrée modifie uniquement le handle");
    check(corvus_cgb_read_blob(b, CORVUS_CGB_STATE, other, size_b) == CORVUS_CGB_OK &&
          memcmp(saved, other, size_a) == 0, "Autre handle inchangé");
    check(corvus_cgb_write_blob(a, CORVUS_CGB_STATE, saved, size_a) == CORVUS_CGB_OK, "Restauration entrée");

    int16_t audio_a[2 * AUDIO_CAPACITY], audio_b[2 * AUDIO_CAPACITY];
    uint32_t count_a = 100, count_b = 0;
    check(corvus_cgb_read_audio(a, NULL, 0, &count_a) == CORVUS_CGB_OK && count_a == 0, "Audio capacité nulle");
    check(corvus_cgb_read_audio(a, NULL, 1, &count_a) == CORVUS_CGB_INVALID_ARGUMENT &&
          count_a == 0, "Audio tampon nul");
    check(corvus_cgb_read_audio(a, audio_a, 13, &count_a) == CORVUS_CGB_OK && count_a == 13, "Lecture audio partielle");
    check(corvus_cgb_read_audio(a, audio_a + 26, AUDIO_CAPACITY - 13, &count_a) == CORVUS_CGB_OK,
          "Suite FIFO");
    count_a += 13;
    check(corvus_cgb_read_audio(b, audio_b, AUDIO_CAPACITY, &count_b) == CORVUS_CGB_OK &&
          count_a == count_b && count_b > 0 &&
          memcmp(audio_a, audio_b, 2u * count_b * sizeof(int16_t)) == 0, "Groupement audio déterministe");
    int nonzero = 0;
    for (uint32_t i = 0; i < 2u * count_b; ++i) if (audio_b[i] != 0) nonzero = 1;
    check(nonzero, "Audio PCM16 non silencieux");
    check(corvus_cgb_read_audio(a, audio_a, AUDIO_CAPACITY, &count_a) == CORVUS_CGB_OK &&
          count_a == 0, "FIFO retirée");
    free(saved);
    saved = save(a, &size_a);
    frame(a);
    uint8_t* future = save(a, &size_b);
    check(corvus_cgb_write_blob(a, CORVUS_CGB_STATE, saved, size_a - 1) == CORVUS_CGB_INVALID_ARGUMENT,
          "Taille état invalide");
    saved[0] ^= 0x80u;
    check(corvus_cgb_write_blob(a, CORVUS_CGB_STATE, saved, size_a) == CORVUS_CGB_INVALID_DATA &&
          corvus_cgb_read_blob(a, CORVUS_CGB_STATE, other, size_b) == CORVUS_CGB_OK &&
          memcmp(other, future, size_b) == 0, "Import atomique");
    saved[0] ^= 0x80u;
    check(corvus_cgb_write_blob(a, CORVUS_CGB_STATE, saved, size_a) == CORVUS_CGB_OK, "Restauration");
    frame(a);
    check(corvus_cgb_read_blob(a, CORVUS_CGB_STATE, other, size_b) == CORVUS_CGB_OK &&
          memcmp(future, other, size_b) == 0, "Rejeu trame complète");
    check(corvus_cgb_blob_size(a, CORVUS_CGB_BATTERY_RAM) == 0 &&
          corvus_cgb_blob_size(a, CORVUS_CGB_BATTERY_RTC) == 0 &&
          corvus_cgb_blob_size(a, 99) == 0, "Blocs absents");
    free(saved); free(other); free(future);
    corvus_cgb_destroy(a); corvus_cgb_destroy(b);
}

static void battery(void) {
    const uint8_t loop[] = {0x18,0xfe};
    corvus_cgb_handle* handle = open_rom(0x10, 2, loop, sizeof loop);
    const uint32_t ram_size = corvus_cgb_blob_size(handle, CORVUS_CGB_BATTERY_RAM);
    const uint32_t rtc_size = corvus_cgb_blob_size(handle, CORVUS_CGB_BATTERY_RTC);
    check(ram_size == 8192 && rtc_size == 10, "Géométrie batterie");
    uint8_t* ram = allocate(ram_size);
    memset(ram, 0x5a, ram_size);
    check(corvus_cgb_write_blob(handle, CORVUS_CGB_BATTERY_RAM, ram, ram_size) == CORVUS_CGB_OK,
          "Import RAM");
    memset(ram, 0, ram_size);
    check(corvus_cgb_read_blob(handle, CORVUS_CGB_BATTERY_RAM, ram, ram_size) == CORVUS_CGB_OK &&
          ram[0] == 0x5a && ram[ram_size - 1] == 0x5a, "Export RAM");
    uint8_t rtc[10], expected[10];
    check(corvus_cgb_read_blob(handle, CORVUS_CGB_BATTERY_RTC, rtc, rtc_size) == CORVUS_CGB_OK, "Export RTC");
    rtc[1] = 37;
    check(corvus_cgb_write_blob(handle, CORVUS_CGB_BATTERY_RTC, rtc, rtc_size) == CORVUS_CGB_OK &&
          corvus_cgb_read_blob(handle, CORVUS_CGB_BATTERY_RTC, expected, rtc_size) == CORVUS_CGB_OK &&
          memcmp(rtc, expected, rtc_size) == 0, "Restaurer RTC");
    rtc[0] ^= 0x80u;
    check(corvus_cgb_write_blob(handle, CORVUS_CGB_BATTERY_RTC, rtc, rtc_size) == CORVUS_CGB_INVALID_DATA &&
          corvus_cgb_read_blob(handle, CORVUS_CGB_BATTERY_RTC, rtc, rtc_size) == CORVUS_CGB_OK &&
          memcmp(rtc, expected, rtc_size) == 0, "RTC invalide, import atomique");
    free(ram); corvus_cgb_destroy(handle);
}

static void execution_errors(void) {
    const uint8_t stop[] = {0x10,0x00,0x18,0xfe};
    const uint8_t off[] = {0xaf,0xe0,0x40,0x18,0xfe};
    const uint8_t fault[] = {0xd3};
    corvus_cgb_handle* a = open_rom(0, 0, stop, sizeof stop);
    corvus_cgb_handle* b = open_rom(0, 0, off, sizeof off);
    corvus_cgb_handle* c = open_rom(0, 0, fault, sizeof fault);
    uint32_t count;
    check(corvus_cgb_run_frame(a, 100, &count) == CORVUS_CGB_STOPPED && count == 3, "STOP sans progression");
    check(corvus_cgb_run_frame(b, 100, &count) == CORVUS_CGB_LIMIT_REACHED && count == 100, "LCD off borné");
    uint32_t size;
    uint8_t* state = save(c, &size);
    check(corvus_cgb_run_frame(c, 100, &count) == CORVUS_CGB_FAULT && count == 1, "Exception confinée");
    check(corvus_cgb_run_frame(c, 100, &count) == CORVUS_CGB_FAULT && count == 0 &&
          corvus_cgb_read_blob(c, CORVUS_CGB_STATE, state, size) == CORVUS_CGB_FAULT &&
          corvus_cgb_set_buttons(c, 1) == CORVUS_CGB_FAULT, "Handle en défaut");
    state[0] ^= 0x80u;
    check(corvus_cgb_write_blob(c, CORVUS_CGB_STATE, state, size) == CORVUS_CGB_INVALID_DATA &&
          corvus_cgb_set_buttons(c, 0) == CORVUS_CGB_FAULT, "Import invalide ne réactive pas le handle");
    state[0] ^= 0x80u;
    check(corvus_cgb_write_blob(c, CORVUS_CGB_STATE, state, size) == CORVUS_CGB_OK &&
          corvus_cgb_set_buttons(c, 0) == CORVUS_CGB_OK, "Restauration après défaut");
    free(state);
    corvus_cgb_destroy(a); corvus_cgb_destroy(b); corvus_cgb_destroy(c);
}

int main(void) {
    arguments();
    replay();
    battery();
    execution_errors();
    return EXIT_SUCCESS;
}
