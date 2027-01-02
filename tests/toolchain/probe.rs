#[link(name = "corvus_phase0")]
unsafe extern "C" {
    fn corvus_phase0_rotate(value: u32) -> u32;
    fn corvus_phase0_standard() -> u32;
    fn corvus_phase0_simd_available() -> u32;
}

fn main() {
    // Ces fonctions C ne manipulent aucun pointeur et ne lèvent pas d'exception.
    let standard = unsafe { corvus_phase0_standard() };
    assert!(standard > 202302);
    for value in [0_u32, 1, 0x1234_5678, 0x8000_0000, u32::MAX] {
        assert_eq!(unsafe { corvus_phase0_rotate(value) }, value.rotate_left(8));
    }
    let simd = unsafe { corvus_phase0_simd_available() };
    println!("C++ mode: {standard}; SIMD feature macro: {simd}; ABI C: OK");
}
