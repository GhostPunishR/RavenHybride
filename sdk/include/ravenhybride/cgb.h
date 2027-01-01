#ifndef RAVENHYBRIDE_CGB_H
#define RAVENHYBRIDE_CGB_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#define RAVEN_CGB_NOEXCEPT noexcept
#else
#define RAVEN_CGB_NOEXCEPT
#endif

typedef struct raven_cgb_handle raven_cgb_handle;
typedef int32_t raven_cgb_status;

enum {
    RAVEN_CGB_OK = 0,
    RAVEN_CGB_INVALID_ARGUMENT = 1,
    RAVEN_CGB_INVALID_DATA = 2,
    RAVEN_CGB_NO_MEMORY = 3,
    RAVEN_CGB_FAULT = 4,
    RAVEN_CGB_LIMIT_REACHED = 5,
    RAVEN_CGB_STOPPED = 6
};

enum {
    RAVEN_CGB_ABI_VERSION = 1,
    RAVEN_CGB_WIDTH = 160,
    RAVEN_CGB_HEIGHT = 144,
    RAVEN_CGB_PIXELS = RAVEN_CGB_WIDTH * RAVEN_CGB_HEIGHT,
    RAVEN_CGB_AUDIO_RATE = 48000,
    RAVEN_CGB_MAX_STEPS = 1000000
};

enum {
    RAVEN_CGB_RIGHT = 1, RAVEN_CGB_LEFT = 2, RAVEN_CGB_UP = 4, RAVEN_CGB_DOWN = 8,
    RAVEN_CGB_A = 16, RAVEN_CGB_B = 32, RAVEN_CGB_SELECT = 64, RAVEN_CGB_START = 128
};

enum {
    RAVEN_CGB_STATE = 0,
    RAVEN_CGB_BATTERY_RAM = 1,
    RAVEN_CGB_BATTERY_RTC = 2
};

uint32_t raven_cgb_abi_version(void) RAVEN_CGB_NOEXCEPT;

// CGB natif, profil post-boot. La ROM est copiée ; aucun pointeur client retenu.
// out_handle doit être libre ; sur erreur il reçoit NULL. Libérer avec destroy.
raven_cgb_status raven_cgb_create(const uint8_t* rom, uint32_t size,
                                   raven_cgb_handle** out_handle) RAVEN_CGB_NOEXCEPT;
void raven_cgb_destroy(raven_cgb_handle* handle) RAVEN_CGB_NOEXCEPT;

// Appels séquentiels sur un handle valide ; ni partage concurrent ni réentrance.
// Tampons valides, correctement alignés, de taille réelle déclarée et sans chevauchement.
// OK à la prochaine VBlank, sinon limite, STOP sans avance, ou défaut.
// out_steps reçoit le nombre de step terminés, y compris les attentes.
raven_cgb_status raven_cgb_run_frame(raven_cgb_handle* handle, uint32_t max_steps,
                                      uint32_t* out_steps) RAVEN_CGB_NOEXCEPT;
raven_cgb_status raven_cgb_set_buttons(raven_cgb_handle* handle, uint8_t pressed) RAVEN_CGB_NOEXCEPT;

// Copie RGB555 (R bits 0-4, G 5-9, B 10-14), taille exacte en pixels.
raven_cgb_status raven_cgb_copy_video(const raven_cgb_handle* handle, uint16_t* pixels,
                                       uint32_t count) RAVEN_CGB_NOEXCEPT;
// PCM16 stéréo L/R entrelacé, capacité en trames audio (deux valeurs par trame).
// Retire seulement les trames écrites, sans avancer le temps. NULL admis si capacité 0.
raven_cgb_status raven_cgb_read_audio(raven_cgb_handle* handle, int16_t* stereo,
                                       uint32_t capacity_frames, uint32_t* out_frames) RAVEN_CGB_NOEXCEPT;

// Blocs opaques : taille exacte en octets, zéro si absent ou kind invalide.
// Un défaut de step bloque l'accès jusqu'à la restauration d'un état complet valide.
uint32_t raven_cgb_blob_size(const raven_cgb_handle* handle, uint32_t kind) RAVEN_CGB_NOEXCEPT;
raven_cgb_status raven_cgb_read_blob(const raven_cgb_handle* handle, uint32_t kind,
                                      uint8_t* bytes, uint32_t size) RAVEN_CGB_NOEXCEPT;
raven_cgb_status raven_cgb_write_blob(raven_cgb_handle* handle, uint32_t kind,
                                       const uint8_t* bytes, uint32_t size) RAVEN_CGB_NOEXCEPT;

#ifdef __cplusplus
}
#endif
#undef RAVEN_CGB_NOEXCEPT

#endif
