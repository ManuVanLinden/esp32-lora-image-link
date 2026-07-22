# Image compression

LoRa is the limiting resource. Reducing the JPEG by one kilobyte can remove several packets and their
associated preambles, acknowledgements, and possible retransmissions. The sender therefore treats encoded
byte count as a first-class constraint.

## Use the camera's JPEG encoder

The OV2640 can emit JPEG directly. This is usually more memory-efficient than capturing an uncompressed
frame and running a software JPEG encoder on the ESP32. The sender should request JPEG from the camera,
measure the returned framebuffer, and transmit those bytes without another lossless compression pass.

Do not gzip, DEFLATE, or LZ4 an ordinary JPEG. JPEG data is already entropy-coded, so another compressor
usually saves little or nothing while consuming RAM and CPU.

## Adaptive capture policy

JPEG size changes with lighting, sensor noise, focus, and scene detail. A quality setting that fits an
empty room may exceed the limit when pointed at foliage. The sender should use a bounded recapture loop:

1. Start at the preferred resolution and JPEG quality.
2. Capture a native JPEG and inspect its byte count.
3. Accept it when it fits the configured image budget.
4. Otherwise increase the camera driver's numeric JPEG quality value in bounded steps. In Espressif's
   camera API, a larger `jpeg_quality` value means stronger compression and lower visual quality.
5. If the quality limit is reached, reduce the frame size and try again.
6. Stop after the configured attempt count and report a clear failure rather than looping forever.

Changing settings requires a new capture; the existing JPEG is not magically made smaller. Release each
rejected framebuffer before taking the next one.

## Tuning order

For very constrained links, tune in this order:

1. **Resolution.** Pixel count has the largest predictable effect. Begin with a thumbnail-sized frame
   such as 160 × 120 and increase only after measuring transfer time.
2. **JPEG quality.** Increase the numeric camera setting until typical and difficult scenes fit the byte
   budget.
3. **Capture conditions.** Stable lighting and reduced sensor noise compress better than a dark, noisy
   scene.
4. **Colour variation.** The sender defaults the OV2640 saturation control to `-2`, which may reduce size
   for some scenes. It is not a guaranteed grayscale encoding; validate output from the exact module.
5. **Capture interval.** A lower duty cycle does not shrink an image, but it makes long airtime more
   manageable and may be legally required.

Cropping to a region of interest can be valuable, but software cropping generally requires decoding or
holding a raw frame. Treat it as an advanced feature and measure peak memory use.

## Choosing a byte budget

The configured maximum must fit:

- the sender's camera framebuffer and working state;
- the receiver's in-progress image buffer;
- the receiver's latest-image buffer or chosen swap strategy; and
- the protocol's fragment-count representation.

A smaller budget improves airtime and delivery probability. It does not guarantee a particular transfer
duration: radio settings, acknowledgement traffic, and retries also matter. Use the project airtime tool
and then validate on hardware.

## Measuring results

Compression claims should report enough context to reproduce them:

| Scene | Dimensions | JPEG quality value | JPEG bytes | Data fragments | Retries | Elapsed time |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Example | 160 × 120 | _record value_ | _record bytes_ | _record count_ | _record count_ | _record time_ |

Use several scenes, including a detailed outdoor view and a dark/noisy view. Do not infer a maximum radio
range or guaranteed image size from one sample.

## Common mistakes

- Assuming a lower numeric `jpeg_quality` means a smaller file. It means better visual quality and often
  a larger file in the ESP32 camera driver.
- Holding rejected framebuffers and exhausting the camera pool.
- Allocating an unbounded second copy of the JPEG just to fragment it.
- Setting a byte budget above the receiver's allocation limit.
- Advertising a fixed compression ratio without stating the scene, dimensions, and quality.
