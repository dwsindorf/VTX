# Draft: "Stars, galaxies and nebulae" (Theory of Operation)

Replacement text for that section of Docs/VTX-Theory-of-Operation.odt.
Paste it in, then delete this file.

---

## Stars, galaxies and nebulae

Deep space has three renderers, chosen by where the eye is, and a shared
model that keeps them consistent.

### The galaxy model

A galaxy is a structured model, not a density expression. GalaxyModel
(Octree.h) holds its components, set from the Galaxy object's controls by
StarTree::volume_model(): an exponential disk with a thin young layer, a
flattened bulge, an optional bar, logarithmic spiral arms warped by noise,
dust lanes along the inner edge of the arms, star nurseries and clusters.
Ellipticals, globular clusters and irregulars use an ellipsoid or a
King-like profile instead.

The model is written once, in GLSL (Shaders/galaxy_model.h), and used by
all the galaxy shaders: galaxy(p) returns the emission at a point and sets
the dust density. The object's noise expressions (dust.expr,
milkyway.expr, nursery.expr, arms.expr) are compiled into it, as for
volumetric clouds, with their orders limited by the pixel footprint and
their value ranges normalized by a table measured on the CPU, so the same
expression looks the same at any distance.

### Outside view: volumetric ray march

From outside, Galaxy::render_object() draws a screen quad and
galaxy_vol.frag marches each pixel's ray through the model's bounds,
accumulating light and reddening dust extinction front to back, then
applies an astrophotographic stretch and exposure. Steps are even from
outside and grow quadratically with distance when the eye is inside the
bounds; the start is jittered per pixel against banding, and steps with
dense dust are sub-sampled so that a single random sample doesn't decide
whether a pixel is dark. The brightest stars are drawn on top as points
(galaxy_stars.vert/frag): positions are sampled on the CPU from the
smooth profiles, and the model decides each star's brightness, color and
the dust between it and the eye.

### Inside view: the night sky

In or near the disk the volumetric march would be slow and would show no
individual stars, so StarTree::update_sky() switches to a night sky, inside
a flat ellipsoid around the disk (with a small hysteresis margin).

- march_sky() samples the model around the eye with galaxy_sample.frag:
  512 x 160 directions at 48 log-spaced distances, each sample the mean
  over its distance step. Emission, the dust envelope and the inputs of the
  dust terms that depend on the noise value (the web, Dust Spread, Dust
  Lit) go into 3D textures. The sky is sampled again only when the eye
  moves more than 2 light years or the galaxy changes.
- galaxy.frag ray-marches those textures per pixel (milkyway()). The dust
  clouds come from the same dust expression evaluated on the GPU, with up
  to 12 sub-samples per step depending on the step's optical depth, so
  the clouds match the outside view and the light of each sub-step is
  dimmed by the dust in front of it.
- compose_sky() builds the star catalog. The number of visible stars is
  set directly (Density x 1000 over the whole sky at exposure 0, scaled by
  the local star density), and their distances follow the model's density
  with a visibility falloff that is cut off past the Near distance, so the
  visible stars are mostly local and spread over the whole sky while the
  Milky Way stays a glow. Exposure adds stars and reaches farther out.
  Each star's size and opacity follow its brightness above the limit.
- The tone map blends the outside view's exposure (near the rim, so the
  two views match at the switch) with one fitted to the band's brightest
  part (deep inside, where light comes from every direction).

Selecting a star and going to it still creates a System, which is how an
effectively unlimited universe is populated on demand.

### Nebulae

A Nebula (OrbitalClass.h) is a ray-marched volume of its own
(Shaders/nebula.frag): domain-warped noise for gas billows and filaments in
a soft envelope, up to eight stars that light the gas and blow cavities in
it, dark dust clouds and pillars, and optional shells for bubbles and
remnants. Its gas, dust and warp expressions are compiled into the shader
with normalized value distributions, like the galaxy's. Nebulae are
children of a galaxy.

### Generated galaxies

Galaxy::getInstance() makes new galaxies from the saved examples in
Objects/Galaxy, filtered by galaxy.type: it loads one at random, then
randomizeVariant() blends it a little toward another example and jitters
its settings, colors and noise expressions within set ranges. A built-in
template is used when there are no examples. Replacing a galaxy keeps the
old one's size, orientation, nebulae and systems.

### Star spikes

An optional artistic effect (Scene Render tab, Star Spikes): the vertex
shaders of the galaxy's point stars enlarge bright stars' points to make
room for diffraction rays, and the fragment shaders draw the star in the
middle and thin rays around it (Shaders/spikes.h).
