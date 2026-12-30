// exposure.slang - how the exposure follows the brightness of the image (ADR-0059 Decision 5): the
// twins of exposure_logic.cpp. Included, never compiled alone.
import layouts.environment;

// Of the measured pixels, from dark to bright, only those between these parts count, so that the disc
// of the sun, a lamp at night or a dark corner does not move the exposure.
static const float kExposureLowPart = 0.1;
static const float kExposureHighPart = 0.9;
// This close to its target the exposure slows down (EV).
static const float kExposureEase = 0.5;
// The exposure that suits a luminance of 1 cd/m2 is EV100 3 (a meter of 12.5 for ISO 100), and
// light is written times 1 / (1.2 * 2^EV100): so much brighter than suits EV100 0.
static const float kExposureMeter = 8.0 * 1.2;

// The bin of `luminance`, written in the exposure `state`; whole at its centre.
float exposure_bin(ExposureParams params, ExposureState state, float luminance) {
    const float suits = log2(clamp(luminance, 1e-10, 65504.0) * kExposureMeter) + state.ev100_offset;
    return clamp((suits - params.first_bin) * params.bins_per_ev, 0.0, float(kExposureBins - 1));
}

// The exposure after this frame, towards the one that suits the mean bin `bin`. It never passes it.
float exposure_after(ExposureParams params, float now, float bin) {
    const float suits = params.first_bin + bin / params.bins_per_ev - params.compensation;
    const float wanted = clamp(suits, params.lowest, params.highest);
    if (params.at_once != 0u) {
        return wanted;
    }
    const float away = wanted - now;
    const float most = away > 0.0 ? params.darken : params.brighten;
    const float moved = min(most, abs(away) * (1.0 - exp(-most / kExposureEase)));
    return now + (away > 0.0 ? moved : -moved);
}
