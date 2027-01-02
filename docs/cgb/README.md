# Documentation CGB

Le cœur Game Boy Color (CGB) est le premier moteur matériel de CorvusCore. Cette documentation organise les contrats, décisions, preuves et limites par responsabilité. Les notes historiques gardent leurs résultats de tests et leurs sources ; elles ne constituent pas une déclaration de compatibilité complète.

| Domaine | Document |
| --- | --- |
| Interpréteur de référence et provenance | [Première tranche](reference.md) |
| CPU SM83, interruptions, veille et JOYP | [CPU](cpu.md) |
| Bus, banques mémoire et horloges | [Mémoire et timing](memory-and-timing.md) |
| OAM DMA, GDMA, HDMA et conflits de bus | [DMA](dma.md) |
| LCD, palettes, PPU et rendu | [PPU](ppu.md) |
| Générateurs audio, mixage et échantillonnage | [APU](apu.md) |
| Cartouches, contrôleurs MBC, RAM et RTC batterie | [Cartouches](cartridge.md) |
| Mise en route sans BIOS propriétaire | [Démarrage](boot.md) |
| Codecs d'état et composition atomique | [États instantanés](save-states.md) |
| Port série et décalage | [Port série](serial.md) |
| Contrat public ABI C et intégration | [SDK](sdk.md) |
| Tests d'intégration et sonde ROM | [Validation](validation.md) |

- [Guide de compilation et tests](../development/toolchain.md)
- [État actuel et travaux à venir](../../ROADMAP.md)
- [Règles d'ingénierie](../../AGENTS.md)
- [Sommaire de la documentation](../README.md)
