# pugixml

- Version: 1.15 (`PUGIXML_VERSION 1150` in `src/pugixml.hpp`)
- Source: EaW-Revised commit 662382e291fbff25143d71aea73b8b1b2eae2881, `third_party/pugixml` (`src/pugixml.hpp`, `src/pugiconfig.hpp`, `src/pugixml.cpp`, `LICENSE.md`), which vendors https://github.com/zeux/pugixml tag v1.15 verbatim
- Licence: MIT (`LICENSE.md`)
- Bytes: every file is copied byte for byte; line endings are not changed (LF upstream)
- SHA-256: `src/pugiconfig.hpp` 981cd9ad3313878817d7b548c9929cc09d3bc42be2c0c1dcb0d77290fc98b92d, `src/pugixml.cpp` 67c3892efba51d4e4eb6ce5609286fd2703aede6ba49a6d2130068cad09e0744, `src/pugixml.hpp` 2555f950fd080e02ff16f36698ddf8d4a46d3a484b9337b4cbfc6300043be734, `LICENSE.md` 0d0b3772af2fa45628a548a3b34583707ebcc68bb6f83ec48ca273aab4a510f1
- Ours: `PugiXmlFL.vcxproj`, `UPSTREAM.md`, `../../OpenSWBF2.PugiXml.props`
- Build: `PUGIXML_NO_XPATH` and `PUGIXML_NO_EXCEPTIONS` are set as project defines from `OpenSWBF2.PugiXml.props`, which every consumer imports so library and consumers see one configuration; `pugiconfig.hpp` is not edited
