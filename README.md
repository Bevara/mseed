# mseed
This filter draws the records of seismometers (miniSEED 2 and 3) as one picture: the curve of each channel, one above the other, on the same time.

| Read | Not read |
|---|---|
| miniSEED 2 and 3; Steim 1 and 2, integers of 16 and 32 bits, floating point, CDSN, SRO, DWWSSN and GEOSCOPE samples | the text of log channels; the answer of the instrument in whole SEED volumes, which are otherwise read |

Each channel has its own scale: the lowest and the highest of its samples are written next to its
name, in the units of the file (counts, most often). A gap stays open. Up to 24 channels are drawn.

The samples, names and dates are those that ObsPy gives on the 26 files of version 2 of the tests of
libmseed that it reads, and those of version 3 are the same as in version 2.

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute mseed_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
