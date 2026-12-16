"""Author GEngine bindings for linear G/B roughness and metal textures.

A packing convention alone does not establish that visibility is present.
Only use 'inferred' when the source has no explicit occlusion slot and its
layout permits optional visibility in R. Never reinterpret an authored AO.
"""


def packed_bindings(texture, *, occlusion, red_extrema=None):
    """Return the channel bindings and an auditable decision for the importer."""
    result = {slot: dict(texture, channel=channel)
              for slot, channel in (("Roughness", "G"), ("Metallic", "B"))}
    if occlusion == "absent":
        return result, "no visibility channel"
    if occlusion == "inferred":
        if red_extrema is None:
            raise ValueError("Inferred occlusion requires full source red extrema")
        lo, hi = red_extrema
        if not 0 <= lo <= hi:
            raise ValueError("Invalid unsigned occlusion range")
        if hi == 0:
            return result, "omitted unconfirmed, uniformly zero visibility"
    elif occlusion != "authored":
        raise ValueError("Specify absent, inferred or authored occlusion")
    result["AO"] = dict(texture, channel="R")
    return result, occlusion + " visibility"
