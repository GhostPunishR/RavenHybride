#ifndef CORVUSCORE_CGB_H
#define CORVUSCORE_CGB_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#define CORVUS_CGB_NOEXCEPT noexcept
#else
#define CORVUS_CGB_NOEXCEPT
#endif

typedef struct corvus_cgb_handle corvus_cgb_handle;
typedef int32_t corvus_cgb_status;

enum {
    CORVUS_CGB_OK = 0,
    CORVUS_CGB_INVALID_ARGUMENT = 1,
    CORVUS_CGB_INVALID_DATA = 2,
    CORVUS_CGB_NO_MEMORY = 3,
    CORVUS_CGB_FAULT = 4,
    CORVUS_CGB_LIMIT_REACHED = 5,
    CORVUS_CGB_STOPPED = 6
};

enum {
    CORVUS_CGB_ABI_VERSION = 1,
    CORVUS_CGB_WIDTH = 160,
    CORVUS_CGB_HEIGHT = 144,
    CORVUS_CGB_PIXELS = CORVUS_CGB_WIDTH * CORVUS_CGB_HEIGHT,
    CORVUS_CGB_AUDIO_RATE = 48000,
    CORVUS_CGB_MAX_STEPS = 1000000
};

enum {
    CORVUS_CGB_RIGHT = 1, CORVUS_CGB_LEFT = 2, CORVUS_CGB_UP = 4, CORVUS_CGB_DOWN = 8,
    CORVUS_CGB_A = 16, CORVUS_CGB_B = 32, CORVUS_CGB_SELECT = 64, CORVUS_CGB_START = 128
};

enum {
    CORVUS_CGB_STATE = 0,
    CORVUS_CGB_BATTERY_RAM = 1,
    CORVUS_CGB_BATTERY_RTC = 2
};

uint32_t corvus_cgb_abi_version(void) CORVUS_CGB_NOEXCEPT;

// CGB natif, profil post-boot. La ROM est copiée ; aucun pointeur client retenu.
// out_handle doit être libre ; sur erreur il reçoit NULL. Libérer avec destroy.
corvus_cgb_status corvus_cgb_create(const uint8_t* rom, uint32_t size,
                                   corvus_cgb_handle** out_handle) CORVUS_CGB_NOEXCEPT;
void corvus_cgb_destroy(corvus_cgb_handle* handle) CORVUS_CGB_NOEXCEPT;

// Appels séquentiels sur un handle valide ; ni partage concurrent ni réentrance.
// Tampons valides, correctement alignés, de taille réelle déclarée et sans chevauchement.
// OK à la prochaine VBlank, sinon limite, STOP sans avance, ou défaut.
// out_steps reçoit le nombre de step terminés, y compris les attentes.
corvus_cgb_status corvus_cgb_run_frame(corvus_cgb_handle* handle, uint32_t max_steps,
                                      uint32_t* out_steps) CORVUS_CGB_NOEXCEPT;
corvus_cgb_status corvus_cgb_set_buttons(corvus_cgb_handle* handle, uint8_t pressed) CORVUS_CGB_NOEXCEPT;

// Copie RGB555 (R bits 0-4, G 5-9, B 10-14), taille exacte en pixels.
corvus_cgb_status corvus_cgb_copy_video(const corvus_cgb_handle* handle, uint16_t* pixels,
                                       uint32_t count) CORVUS_CGB_NOEXCEPT;
// PCM16 stéréo L/R entrelacé, capacité en trames audio (deux valeurs par trame).
// Retire seulement les trames écrites, sans avancer le temps. NULL admis si capacité 0.
corvus_cgb_status corvus_cgb_read_audio(corvus_cgb_handle* handle, int16_t* stereo,
                                       uint32_t capacity_frames, uint32_t* out_frames) CORVUS_CGB_NOEXCEPT;

// Blocs opaques : taille exacte en octets, zéro si absent ou kind invalide.
// Un défaut de step bloque l'accès jusqu'à la restauration d'un état complet valide.
uint32_t corvus_cgb_blob_size(const corvus_cgb_handle* handle, uint32_t kind) CORVUS_CGB_NOEXCEPT;
corvus_cgb_status corvus_cgb_read_blob(const corvus_cgb_handle* handle, uint32_t kind,
                                      uint8_t* bytes, uint32_t size) CORVUS_CGB_NOEXCEPT;
corvus_cgb_status corvus_cgb_write_blob(corvus_cgb_handle* handle, uint32_t kind,
                                       const uint8_t* bytes, uint32_t size) CORVUS_CGB_NOEXCEPT;

#ifdef __cplusplus
}
#endif
#undef CORVUS_CGB_NOEXCEPT

#endif
