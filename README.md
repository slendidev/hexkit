# HexKit

HexKit is a cross platform tracker built in modern C++. Its workflow is
organized around an LSDj-inspired song → chain → phrase hierarchy.

## Features

- LSDj inspired SCPIT layout
- Nice polished and customizable user interface
- Build and edit instruments with multiple synthesis and sampling voices
- Instrument presets
- Cross platfrom

## Get it

You can download a build for your platform from the [releases
page](https://github.com/slendidev/hexkit/releases/latest) or build it yourself
(see below).

## Build

HexKit uses CMake and requires a C++26 capable compiler, CMake 4.5 or newer.

```sh
cmake -S . -B build -GNinja -DPLATFORM=SDL
cmake --build build
```

Because this project uses C++ modules extensively, CMake needs a compatible
generator such as ninja.

## Getting started

Launch HexKit and open or create a project. Arrange song rows with chains, place phrases in chains, then enter notes and instruments in the phrase editor. Use the instrument screen to shape sounds and audition them in your arrangement.

## License

HexKit is licensed under the GNU General Public License, version 3. See [LICENSE](LICENSE) for the full text.
