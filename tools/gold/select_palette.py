"""Full CI8 select palettes and coverage-aware bicubic scaling for KI2 sprites."""

import struct

import numpy as np
import palette_order


def resample(pixels, axis, count, origin, span):
    """Catmull-Rom sampling at destination pixel centers, transparent padding."""
    x = (np.arange(count) + 0.5) * (span / count) - 0.5 + origin
    indices = np.floor(x).astype(int)[:, None] + np.arange(-1, 3)
    d = np.abs(x[:, None] - indices)
    weights = np.where(
        d <= 1, 1 - 2.5 * d * d + 1.5 * d**3, 2 - 4 * d + 2.5 * d * d - 0.5 * d**3
    )
    data = np.moveaxis(pixels, axis, 0)
    weights[(indices < 0) | (indices >= len(data))] = 0
    samples = data[indices.clip(0, len(data) - 1)]
    return np.moveaxis(np.einsum("ij,ijxy->ixy", weights, samples), 0, axis)


def scaled(group, colors, layout):
    from decode_fighters import decode

    data = bytearray(0x90200)
    data[: len(group)] = group
    struct.pack_into("<128H", data, 0x90100, *range(128))
    for offset in struct.unpack_from("<10I", group, 8):
        sprite = decode(data, 0x88000000 + offset, 0)
        h, w = sprite["height"], sprite["width"]
        indices = np.asarray(sprite["colors"]).reshape(h, w)
        coverage = np.frombuffer(sprite["coverage"], "u1").reshape(h, w, 1) / 4
        # Filter coverage and premultiplied color together so that black
        # padding cannot leak into highlights near the outline.
        pixels = np.concatenate((colors[indices] * coverage, coverage), axis=2)
        pixels = resample(
            pixels, 1, 192, sprite["origin_x"] - layout.left, layout.width
        )
        pixels = resample(
            pixels, 0, 272, sprite["origin_y"] + h - layout.height - 4, layout.height
        )
        if layout.mirror:
            pixels = pixels[:, ::-1]
        mask = pixels[:, :, -1] >= 0.5
        yield mask, (pixels[mask, :-1] / pixels[mask, -1:]).clip(0, 31).astype("f")


def nearest(samples, palette):
    # One choice of index must work across all six arcade palettes.
    values = palette.astype("f")
    norm = (values**2).sum(axis=1)
    result = []
    for start in range(0, len(samples), 2048):
        block = samples[start : start + 2048]
        if palette_order.portable():
            result.append(palette_order.select(block, values, norm))
        else:
            cost = norm - 2 * (block @ values.T)
            result.append(cost.argmin(axis=1))
    return np.concatenate(result)


def blends(samples, fixed):
    # Preserve the 127 opaque arcade entries exactly. Learn just the upper
    # 128 entries from interpolated colors, using the same table for all poses.
    train = samples[::9]
    error = train - fixed[nearest(train, fixed)]
    cells = [np.flatnonzero((error**2).sum(axis=1) > 1)]
    for _ in range(7):
        children = []
        for cell in cells:
            values = train[cell]
            channel = values.var(axis=0).argmax()
            split = len(cell) // 2
            order = values[:, channel].argsort(kind="stable")
            children.extend((cell[order[:split]], cell[order[split:]]))
        cells = children
    extra = np.array([train[cell].mean(axis=0) for cell in cells])
    for _ in range(6):
        labels = nearest(train, np.vstack((fixed, extra))) - len(fixed)
        for i in np.unique(labels[labels >= 0]):
            extra[i] = train[labels == i].mean(axis=0)
    return extra.round()


def jago_colors(rgb):
    # Green, purple, red, yellow, black and white are the native KI2 variants.
    # Derive blue and olive for the two extra Gold costumes. Use the white
    # variant's intensity for Gold's special gold and shadow slots.
    white, black, red, yellow, green, purple = rgb
    # Restrict recoloring to the green cloth, leaving metal and skin alone.
    cloth = np.clip((green[:, 1:2] - green[:, 0:1] - 1) / 2, 0, 1)
    cyan = green[:, [2, 0, 1]].copy()
    cyan[:, 1] = 0.8 * green[:, 1] + 0.2 * green[:, 2]
    cyan[:, 2] = np.minimum(31, green[:, 1] * 1.20)
    blue = green + (cyan - green) * cloth
    olive = green + ((yellow + black - 2 * green) / 3) * cloth
    return [blue, green, purple, olive, red, yellow, black, white]


# Position of each KI2 palette in Gold's costume order. Two pairs really
# are duplicates in the source. Keep those in a single slot so the other
# Gold costumes can still be distinguished.
SLOTS = {
    "jago": (7, 6, 4, 5, 1, 2),
    "combo": (0, 5, 3, 6, 2, 2),
    "spinal": (0, 1, 4, 7, 5, 3),
    "tusk": (0, 1, 5, 2, 3, 6),
    "glacius": (0, 1, 6, 2, 3, 4),
    "fulgore": (0, 3, 6, 4, 1, 2),
    "kimwu": (3, 1, 6, 7, 3, 0),
    "sabrewulf": (1, 7, 0, 2, 6, 5),
    "orchid": (5, 3, 4, 2, 6, 7),
    "maya": (3, 2, 1, 6, 5, 7),
    "gargos": (2, 5, 6, 1, 3, 0),
}


def extra_colors(name, rgb, gold, slots, missing):
    # Gold adds saturated cloth colors that have no equivalent in KI2.
    # Isolate the fabric by comparing two native variants of the same pose.
    if name in ("maya", "kimwu", "orchid"):
        if name == "maya":
            blue, red, base = rgb[3:6]
            contrast = np.minimum(blue[:, 2] - blue[:, 0], red[:, 0] - red[:, 2])
            hues = {0: (0.36, 1, 0.04), 4: (0.03, 0.78, 0.73)}
        else:
            if name == "kimwu":
                base = rgb[3]
                hues = {2: (0.12, 0.83, 1), 4: (0.08, 0.94, 0.12), 5: (0.13, 0.43, 1)}
            else:
                base = rgb[5]
                hues = {0: (0.08, 1, 0.12), 1: (0.08, 0.26, 1)}
            contrast = base[:, 1] - rgb[0, :, 1]
        amount = np.clip((contrast[:, None] - 1) / 5, 0, 1)
        light = base.max(axis=1, keepdims=True)
        for slot in missing:
            yield base + amount * (light * hues[slot] - base)
        return
    # Fit the extra costumes to Gold's changing palette slots. Compare the
    # same shade across variants and transfer its change in color, retaining
    # the detail of the source for fixed areas such as skin and hair.
    banks = (gold[..., None] >> [11, 6, 1]) & 31
    ordinary = len(gold) - 2
    valid = (gold[:ordinary] & 1).all(axis=0)
    banks = banks[:, valid, :]
    refs = banks[list(slots)]
    delta = rgb[:, :, None, :] - refs[:, None, :, :]
    distance = (delta**2).mean(axis=(0, 3))
    weights = (distance + 2.0) ** -3
    weights /= weights.sum(axis=1, keepdims=True)
    reference = rgb.mean(axis=0)
    change = np.ptp(rgb, axis=0).max(axis=1)
    amount = np.clip((change[:, None] - 1) / 5, 0, 1)
    for slot in missing:
        tint = weights @ (banks[slot] - refs.mean(axis=0))
        yield np.clip(reference + amount * tint, 0, 31)


def gold_colors(name, rgb, gold):
    ordinary = len(gold) - 2
    if name == "jago":
        variants = jago_colors(rgb)
        intensity = rgb[0].mean(axis=1)
    else:
        slots = SLOTS[name]
        variants = [None] * ordinary
        for slot, colors in zip(slots, rgb, strict=True):
            if variants[slot] is not None and not np.array_equal(
                variants[slot], colors
            ):
                raise ValueError(f"Conflicting KI2 colors for {name} slot {slot}")
            variants[slot] = colors
        missing = [i for i, v in enumerate(variants) if v is None]
        for slot, colors in zip(
            missing, extra_colors(name, rgb, gold, slots, missing), strict=True
        ):
            variants[slot] = colors
        intensity = variants[0].mean(axis=1)
    for i, bank in enumerate(gold[ordinary:]):
        ramp = (bank[(bank & 1) == 1, None] >> [11, 6, 1]) & 31
        if i == 0 and name != "jago":
            # Avoid weighting repeated dark shades in the metallic costume.
            ramp = np.unique(ramp, axis=0)
        ramp = ramp[ramp.sum(axis=1).astype(np.complex128).argsort()]
        variants.append(ramp[np.rint(intensity * (len(ramp) - 1) / 31).astype(int)])
    # Gargos has one fewer costume. Keep a constant ten-table stride.
    while len(variants) < 10:
        variants.append(variants[-1])
    return np.rint(variants).astype(np.uint16)


def convert(group, palettes, gold, name, layout):
    raw = np.frombuffer(palettes, "<u2").reshape(6, 128)
    colors = (
        ((raw[..., None] >> [0, 5, 10]) & 31)
        .transpose(1, 0, 2)
        .reshape(128, 18)
        .astype("f")
    )
    masks, pixels = zip(*scaled(group, colors, layout), strict=True)
    samples = np.concatenate(pixels)
    palette = np.vstack((colors, blends(samples, colors[1:])))
    indices = nearest(samples, palette[1:]) + 1
    frames = np.zeros((10, 272, 192), dtype="u1")
    start = 0
    for frame, mask, pose in zip(frames, masks, pixels, strict=True):
        frame[mask] = indices[start : start + len(pose)]
        start += len(pose)
    rgb = gold_colors(name, palette.reshape(256, 6, 3).transpose(1, 0, 2), gold)
    rgba = (rgb[:, :, 0] << 11) | (rgb[:, :, 1] << 6) | (rgb[:, :, 2] << 1) | 1
    rgba[:, 0] = 0
    return frames, rgba.astype(">u2").tobytes()
