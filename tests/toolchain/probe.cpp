#include <bit>
#include <cstdint>
#include <string_view>
#include <version>

#if defined(_MSVC_LANG) && !defined(__clang__)
constexpr long cpp_standard = _MSVC_LANG;
#else
constexpr long cpp_standard = __cplusplus;
#endif

static_assert(cpp_standard > 202302L, "Le mode C++26 est requis");

#if defined(__cpp_static_assert) && __cpp_static_assert >= 202306L
static_assert(std::rotl(std::uint32_t{0x12345678}, 8) == 0x34567812,
              std::string_view{"Rotation compilee"});
#endif

#ifdef _WIN32
#define CORVUS_PHASE0_EXPORT __declspec(dllexport)
#else
#define CORVUS_PHASE0_EXPORT
#endif

extern "C" CORVUS_PHASE0_EXPORT std::uint32_t corvus_phase0_rotate(std::uint32_t value) noexcept {
    return std::rotl(value, 8);
}

extern "C" CORVUS_PHASE0_EXPORT std::uint32_t corvus_phase0_standard() noexcept {
    return static_cast<std::uint32_t>(cpp_standard);
}

extern "C" CORVUS_PHASE0_EXPORT std::uint32_t corvus_phase0_simd_available() noexcept {
#if defined(__cpp_lib_simd)
    return 1;
#else
    return 0;
#endif
}
