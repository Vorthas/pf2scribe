#!/usr/bin/env python3
"""Make the background of an image transparent (white unless told otherwise)
while keeping the creature solid, even where dark, soft-edged parts (a shadow,
smoke, a hole the creature comes out of) fade into the background.

How it works:
  1. "Colour to alpha" against white (like GIMP's tool): each pixel is taken as
     some colour blended over white, and the white is taken back out. Pure white
     becomes fully transparent, pale smoke partly transparent. Anything at least
     --solid opaque is made fully opaque, so dark areas stay solid; the colours
     are solved again so the image over white looks exactly as before.
  2. The creature is protected: pixels with at least --chroma of colour (the
     difference between their strongest and weakest channel) are the creature,
     cleaned of specks, with small gaps closed and enclosed pale highlights
     filled in. They keep their original colour, fully opaque. Enclosed areas
     that are near-white and at least 3 pixels across (holes in leaves,
     the gap between an arm and the body) are background after all.
  3. Everything the creature encloses is kept solid too (pale teeth, saliva,
     bone), except holes of clean background with a hard edge. Only what is
     open to the outside can be see-through, so smoke around the creature
     still is. --no-solid-inside skips this step, for smoke or glass that the
     creature encloses.

This suits art whose creature is coloured and whose background effects are
grey or black. For an all-grey creature, use --chroma 256 to skip step 2
(with --no-solid-inside as well, everything goes through colour to alpha).

Other backgrounds (--background):
  '#a7b9cf'  any plain colour; the steps above, against that colour.
  auto       a plain colour, sampled along the image's edges. Warns when the
             edges aren't one colour.
             With --flat, either of these (or white) is treated as an empty
             picture of that colour, compared as for FILE below: better for a
             creature that is pale or encloses gaps, which the steps above
             leave patchy or fill in. --tolerance and --smoke apply;
             --chroma, --solid and --no-solid-inside don't.
  pattern    a panel with a top-to-bottom gradient and thin lighter lines over
             it (the hexagon panels of the Trails creature pictures). Works
             differently: whatever matches the panel and is reachable from the
             edges is removed, then enclosed gaps that match it, and the
             outline is softened. The rest stays solid, so smoke and shadows
             aren't kept see-through. --chroma, --solid and
             --no-solid-inside don't apply.
  FILE       a picture of the same background, empty. Far more exact than
             pattern: each pixel is compared with the same one in FILE, so
             pale creatures on a pale panel work too. For the Trails panels
             that is trails-panel.png (256x256, rebuilt from five creature
             pictures); it's resized if the image has another size, which is
             less exact. --tolerance is how far a pixel may be off and still
             be background: 12 by default, about 6 for a creature with nearly
             the panel's colours (at the price of a rougher outline). --smoke
             keeps thin grey veils around the creature see-through.

Usage: make_transparent.py IMAGE [-o OUTPUT] [--background B] [--preview]
                           [--no-solid-inside] [--chroma N] [--solid A]
                           [--tolerance N] [--smoke] [--flat]
  Writes IMAGE-transparent.png next to IMAGE unless -o is given; never
  overwrites IMAGE itself. --preview also writes OUTPUT's name with -preview:
  the result enlarged on dark, green and magenta, to spot leftovers. Needs
  numpy and Pillow.

Example (used for Wallmaster.png, 2026-10-04, with the defaults):
  tools/scripts/make_transparent.py Wallmaster.png
  tools/scripts/make_transparent.py DekuBaba.jpg --preview
  tools/scripts/make_transparent.py GustInferno.png --background pattern --preview
  tools/scripts/make_transparent.py AbyssSprite.png --background trails-panel.png --smoke
  tools/scripts/make_transparent.py Bahamut.png --background auto --flat --preview
"""
import argparse
import collections
import pathlib
import sys

import numpy as np
from PIL import Image, ImageColor, ImageDraw, ImageFilter

WHITE = (255, 255, 255)


def opened(mask, size):
    """`mask` (bool) without the parts narrower than `size` pixels."""
    image = Image.fromarray((mask * 255).astype(np.uint8))
    image = image.filter(ImageFilter.MinFilter(size)).filter(ImageFilter.MaxFilter(size))
    return np.asarray(image) > 0


def grown(mask, size):
    image = Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(size))
    return np.asarray(image) > 0


def chroma_over(rgb, background):
    """How coloured each pixel is, not counting colour that shows through
    from the background."""
    tint = np.array(background, float) - np.mean(background)
    if not tint.any():
        return rgb.max(2) - rgb.min(2)
    own = rgb - rgb.mean(2, keepdims=True)
    through = np.clip((own @ tint) / (tint @ tint), 0, 1)
    own = own - through[..., None] * tint
    return own.max(2) - own.min(2)


def creature_mask(rgb, chroma_min, background=WHITE):
    """True where the pixel belongs to the (coloured) creature."""
    chroma = chroma_over(rgb, background)
    coloured = chroma >= chroma_min
    mask = Image.fromarray((coloured * 255).astype(np.uint8))
    mask = mask.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.MaxFilter(3))  # drop specks
    mask = mask.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.MinFilter(5))  # close small gaps
    # Fill enclosed holes (pale highlights): flood the outside from the
    # corners; whatever it doesn't reach is the creature.
    outside = Image.eval(mask, lambda v: 255 - v)
    w, h = outside.size
    for seed in [(0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)]:
        if outside.getpixel(seed) == 255:
            ImageDraw.floodfill(outside, seed, 128)
    creature = np.asarray(outside) != 128

    # Enclosed near-background areas at least 3 pixels across are holes in the
    # creature, not highlights: background, with their soft rims (the
    # colourless pixels next to them).
    near = creature & ~coloured & (np.abs(rgb - np.array(background, float)).max(2) <= 20)
    holes = opened(near, 3)
    holes = grown(holes, 3) & ~coloured
    return creature & ~holes


def make_transparent(image, chroma_min=22, solid=0.7, background=WHITE, solid_inside=True):
    rgba = np.asarray(image.convert("RGBA")).astype(float)
    rgb = rgba[..., :3]
    back = np.array(background, float)

    # The least alpha that explains each pixel as a colour over the
    # background, scaled so that `solid` and above become fully opaque.
    darker = (back - rgb) / np.maximum(back, 1)
    lighter = (rgb - back) / np.maximum(255 - back, 1)
    # So close to white, "lighter than the background" can only be noise, which
    # the division would blow up to fully opaque.
    lighter[..., 255 - back < 16] = 0
    alpha = np.maximum(darker, lighter).max(2)
    if tuple(background) != WHITE:
        alpha[np.abs(rgb - back).max(2) <= 4] = 0  # noise in a plain colour
    unscaled = alpha
    alpha = np.minimum(1, alpha / solid)
    safe = np.where(alpha > 0, alpha, 1)
    colour = np.clip((rgb - (1 - alpha[..., None]) * back) / safe[..., None], 0, 255)

    creature = creature_mask(rgb, chroma_min, background)
    if solid_inside:
        coloured = opened(chroma_over(rgb, background) >= chroma_min, 3)
        creature = inside_mask(rgb, unscaled, coloured, solid, background)
    out = np.empty_like(rgba)
    out[..., :3] = np.where(creature[..., None], rgb, colour)
    out[..., 3] = np.where(creature, 255, alpha * 255) * (rgba[..., 3] / 255)
    result = np.round(out).astype(np.uint8)

    # Over the background the result should look like the original.
    a = result[..., 3:] / 255
    difference = np.abs(result[..., :3] * a + back * (1 - a) - rgb).max()
    return Image.fromarray(result, "RGBA"), creature.sum(), difference


def inside_mask(rgb, alpha, creature, solid, background):
    """For step 3: True where a pixel is enclosed by the creature and
    isn't a hole through it. `alpha` is the opacity before `solid`."""
    h, w = alpha.shape
    # What the outside reaches without squeezing through gaps in an outline
    # (the mask is thinned by a pixel first, and the result grown back).
    # A thin dark line is an outline even where it's faint; smoke has none.
    levels = Image.fromarray((alpha * 255).astype(np.uint8))
    levels = levels.filter(ImageFilter.MinFilter(5)).filter(ImageFilter.MaxFilter(5))
    outline = alpha - np.asarray(levels) / 255 > 0.2
    passable = (alpha < solid) & ~creature & ~outline
    wide = np.pad(~grown(~passable, 3), 1, constant_values=True)
    for py, px in components(wide):
        break  # the first one starts at the padding: the outside
    reached = np.zeros_like(wide)
    reached[py, px] = True
    reached = reached[1:-1, 1:-1]
    for _ in range(2):
        reached = grown(reached, 3) & (alpha < solid)
    enclosed = ~reached

    # A hole is clean background with a hard edge; a highlight fades out.
    clean = np.abs(rgb - np.array(background, float)).max(2) <= 8
    holes = np.zeros((h, w), bool)
    for py, px in components(clean & enclosed):
        if len(py) < 4:
            continue
        y0, x0 = max(0, py.min() - 4), max(0, px.min() - 4)
        area = np.s_[y0:py.max() + 5, x0:px.max() + 5]
        part = np.zeros_like(clean[area])
        part[py - y0, px - x0] = True
        ring = grown(part, 7) & ~grown(part, 3)
        if np.median(alpha[area][ring]) >= 0.4:
            holes[py, px] = True
    for _ in range(3):  # their soft rims
        holes |= grown(holes, 3) & (alpha < solid)
    return enclosed & ~holes


def edge_colour(image):
    """The median colour along the edges of the image's opaque part, and how
    much of the edge is close to it (0 to 1)."""
    rgba = np.asarray(image.convert("RGBA")).astype(int)
    ys, xs = np.nonzero(rgba[..., 3] > 250)
    if not len(ys):
        sys.exit("The image is already fully transparent.")
    part = rgba[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    edge = np.concatenate([part[:3].reshape(-1, 4), part[-3:].reshape(-1, 4),
                           part[:, :3].reshape(-1, 4), part[:, -3:].reshape(-1, 4)])
    edge = edge[edge[:, 3] > 250][:, :3]
    colour = np.median(edge, axis=0)
    close = (np.abs(edge - colour).max(1) <= 12).mean()
    return tuple(int(c) for c in colour), close


def components(mask, diagonal=False):
    """The connected parts of `mask`, each as (ys, xs)."""
    steps = [(1, 0), (-1, 0), (0, 1), (0, -1)]
    if diagonal:
        steps += [(1, 1), (1, -1), (-1, 1), (-1, -1)]
    h, w = mask.shape
    left = mask.copy()
    for y, x in zip(*np.nonzero(mask)):
        if not left[y, x]:
            continue
        left[y, x] = False
        queue, part = collections.deque([(y, x)]), []
        while queue:
            at = queue.popleft()
            part.append(at)
            for dy, dx in steps:
                ny, nx = at[0] + dy, at[1] + dx
                if 0 <= ny < h and 0 <= nx < w and left[ny, nx]:
                    left[ny, nx] = False
                    queue.append((ny, nx))
        yield tuple(np.array(part).T)


def shifted(values, dx, dy):
    """`values` moved so that [y, x] holds what was at [y + dy, x + dx]
    (between pixels: blended); NaN outside."""
    h, w = values.shape
    x0, y0 = int(np.floor(dx)), int(np.floor(dy))
    fx, fy = dx - x0, dy - y0
    pad = np.full((h + 1, w + 1), np.nan)
    ys, xs = np.arange(h + 1) + y0, np.arange(w + 1) + x0
    oky, okx = (ys >= 0) & (ys < h), (xs >= 0) & (xs < w)
    pad[np.ix_(oky, okx)] = values[np.ix_(ys[oky], xs[okx])]
    return ((pad[:-1, :-1] * (1 - fx) + pad[:-1, 1:] * fx) * (1 - fy)
            + (pad[1:, :-1] * (1 - fx) + pad[1:, 1:] * fx) * fy)


def expected_lines(line, left, right):
    """How strong the hexagon lines should be at each pixel, from the same
    place in the other hexagons. `line` is the strength seen, NaN where it
    can't be told. None if no such grid is found."""
    h, w = line.shape
    width = right - left + 1
    sides = line.copy()  # without the middle, where the creature is
    sides[:, left + round(width * 0.3):right - round(width * 0.3) + 1] = np.nan
    sides[:, :left + round(width * 0.05)] = sides[:, right - round(width * 0.05) + 1:] = np.nan
    sides[:np.nonzero(np.isfinite(line).any(1))[0].min() + round(width * 0.05)] = np.nan \
        if np.isfinite(line).any() else np.nan

    def mismatch(dx, dy):
        difference = np.abs(sides - shifted(sides, dx, dy))
        seen = np.isfinite(difference)
        return difference[seen].mean() if seen.sum() > 400 else np.inf

    # Hexagons repeat straight down every `tall`, and half of that down in the
    # next column, `wide` across.
    talls = np.arange(width * 0.05, width * 0.2, 0.25)
    scores = [mismatch(0, t) for t in talls]
    if not np.isfinite(scores).any():
        return None
    tall = talls[int(np.argmin(scores))]
    wides = np.arange(tall * 0.75, tall * 1.0, 0.25)
    across = [mismatch(x, tall / 2) for x in wides]
    wide = wides[int(np.argmin(across))]
    usual = np.median([score for score in scores if np.isfinite(score)])
    if max(min(scores), min(across)) > usual * 0.75:
        return None

    samples = []
    for column in range(-int(width / wide) - 1, int(width / wide) + 2):
        for row in range(-int(h / tall) - 1, int(h / tall) + 2):
            dy = row * tall + (column % 2) * tall / 2
            if abs(dy) < h and (column or row):
                samples.append(shifted(sides, column * wide, dy))
    samples = np.array(samples)
    samples = samples[np.isfinite(samples).any((1, 2))]
    covered = np.isfinite(samples).any(0)
    expected = np.zeros((h, w))
    expected[covered] = np.nanmedian(samples[:, covered], axis=0)
    return expected


def remove_pattern(image):
    """For --background pattern: see the top of the file."""
    rgba = np.asarray(image.convert("RGBA")).astype(float)
    rgb, opaque = rgba[..., :3], rgba[..., 3] > 250
    h, w = opaque.shape
    if not opaque.any():
        sys.exit("The image is already fully transparent.")
    ys, xs = np.nonzero(opaque)
    top, bottom, left, right = ys.min(), ys.max(), xs.min(), xs.max()
    width = right - left + 1

    # The gradient: per row, the darker pixels (not the lines) of a strip
    # near each side.
    near, far = max(1, round(width * 0.03)), max(3, round(width * 0.14))
    strips = np.r_[left + near:left + far, right - far + 1:right - near + 1]
    base = np.full((h, 1, 3), 255.0)
    for y in range(top, bottom + 1):
        row = rgb[y, strips][opaque[y, strips]]
        if len(row):
            light = row.sum(1)
            base[y, 0] = np.median(row[light <= np.percentile(light, 60)], axis=0)

    # Panel pixels lie between their row's colour and white (the lines).
    # Cool ones may be further off: compression noise.
    to_white = 255 - base
    line = np.clip(((rgb - base) * to_white).sum(2)
                   / np.maximum((to_white ** 2).sum(2), 1), 0, 1)
    off = np.sqrt(((rgb - base - line[..., None] * to_white) ** 2).sum(2))
    warm = rgb[..., 0] - rgb[..., 2]
    light, base_light = rgb.mean(2), base.mean(2)
    # Where the lines should be, from the rest of the panel: pale parts of the
    # creature don't match that, though their colours would.
    tinted = (to_white.max(2) > 14) & opaque
    expected = expected_lines(np.where(tinted, line, np.nan), left, right)
    if expected is None:
        print("Warning: no repeating hexagon lines found; pale parts of the creature "
              "may be removed.", file=sys.stderr)
        pale = np.zeros((h, w), bool)
    else:
        # A line may be a pixel off, so the strongest one nearby counts.
        near_by = np.pad(expected, 1, mode="edge")
        strongest = np.max([near_by[dy:dy + h, dx:dx + w]
                            for dy in range(3) for dx in range(3)], axis=0)
        wrong = (line - strongest) * np.sqrt((to_white ** 2).sum(2))
        pale = tinted & (wrong > 14)
    strict = off < 16
    loose = strict | ((warm < 6) & (off < 45) & (light > base_light - 28))
    # The panel's frame: pale and colourless, along the edges.
    yy, xx = np.mgrid[:h, :w]
    rim = np.minimum.reduce([yy - top, bottom - yy, xx - left, right - xx]) < width * 0.035
    frame = rim & (warm < 6) & (light > base_light - 60)

    loose &= ~pale
    outside = np.pad(loose | frame | ~opaque, 1, constant_values=True)
    background = np.zeros((h, w), bool)
    for py, px in components(outside):
        if py[0] == 0 and px[0] == 0:
            inner = (py > 0) & (py <= h) & (px > 0) & (px <= w)
            background[py[inner] - 1, px[inner] - 1] = True
            break
    # Enclosed gaps.
    for py, px in components(loose & ~background, diagonal=True):
        if len(py) >= 3 and (off[py, px] < 28).mean() >= 0.5:
            background[py, px] = True
    # Narrow bites into the creature that lack the panel's blue-green tint
    # are pale parts of it: close them.
    tint = rgb[..., 1] - rgb[..., 0]
    untinted = tint < (1 - line) * (base[..., 1] - base[..., 0]) * 0.5
    closed = ~grown(~grown(~background, 5), 5)
    background &= ~(closed & untinted & opaque & ~frame)
    for fewest, diagonal in [(6, False), (40, True)]:  # specks
        for py, px in components(~background, diagonal):
            if len(py) < fewest:
                background[py, px] = True

    return softened(rgba, background, base_light), (~background).sum()


def softened(rgba, background, base_light):
    """The image without its `background` (a mask), with a soft outline: each
    pixel next to the background is solved as a blend of the background
    beside it and the creature just inside. `base_light` is how light the
    background is there."""
    rgb = rgba[..., :3]
    h, w = background.shape
    edge = grown(background, 3) & ~background
    core = ~background & ~edge
    alpha, out = np.where(background, 0.0, 1.0), rgb.copy()
    for y, x in zip(*np.nonzero(edge)):
        def around(mask, r):
            area = np.s_[max(0, y - r):y + r + 1, max(0, x - r):x + r + 1]
            return rgb[area][mask[area]]
        back = around(background, 1).mean(0)
        inside = around(core, 1)
        if not len(inside):
            inside = around(core, 2)
        if not len(inside):
            inside = around(edge, 1)
            inside = inside[np.argsort(((inside - back) ** 2).sum(1))[-2:]]
        inside, pixel = inside.mean(0), rgb[y, x]
        if pixel.mean() > back.mean() + 10 and base_light[y, 0] < 235:
            continue  # a highlight on the outline, lighter than the panel
        span = inside - back
        a = np.clip(((pixel - back) @ span) / max(span @ span, 1), 0, 1)
        if a > 0.92:
            continue
        alpha[y, x] = a if a > 0.05 else 0
        out[y, x] = np.clip(back + (pixel - back) / a, 0, 255) if a > 0.4 else inside
    for py, px in components(alpha > 0):
        if len(py) < 6:
            alpha[py, px] = 0  # specks the softening cut loose
    out[alpha == 0] = 0
    result = np.dstack([out, alpha * rgba[..., 3]]).round().astype(np.uint8)
    return Image.fromarray(result, "RGBA")


def remove_picture(image, picture, smoke=False, tolerance=12):
    """For --background FILE: `picture` is the same background, empty."""
    rgba = np.asarray(image.convert("RGBA")).astype(float)
    back = np.asarray(picture.convert("RGB")).astype(float)
    rgb, opaque = rgba[..., :3], rgba[..., 3] > 250
    h, w = opaque.shape
    off = np.abs(rgb - back).max(2)
    off[~opaque] = 0

    # What matches the picture and is reachable from the edges, and enclosed
    # gaps that match it and aren't just a thin line of pale creature.
    if smoke:
        tolerance = min(tolerance, 6)  # faint smoke is worth more than noise
    same = off <= tolerance
    for py, px in components(~same, diagonal=True):
        if len(py) < 40:
            same[py, px] = True  # noise in the background
    background = np.zeros((h, w), bool)
    for py, px in components(np.pad(same, 1, constant_values=True)):
        inner = (py > 0) & (py <= h) & (px > 0) & (px <= w)
        background[py[inner] - 1, px[inner] - 1] = True
        break  # the first one starts at the padding: the outside
    broad = opened(same, 3)
    for py, px in components(same & ~background):
        if len(py) >= 12 and broad[py, px].any():
            background[py, px] = True
    if smoke:
        return with_smoke(rgba, back, background)
    # Compression noise around the creature: a little further, into pixels
    # that nearly match. Not with a low tolerance, for pale creatures.
    for _ in range(2):
        background |= grown(background, 3) & (off <= 4 * (tolerance - 6))
    # Between thin dark strands (hair) that noise is all there is.
    body = opened(~background, 3)
    background |= ~body & (off <= 4 * (tolerance - 6)) & (rgb.mean(2) > back.mean(2) - 12)

    # Solve the outline as a blend of the picture and the creature: the part
    # just inside or, in thin parts, the pixel nearby that stands out most.
    edge = grown(background, 3) & ~background
    core = ~background & ~edge
    alpha, out = np.where(background, 0.0, 1.0), rgb.copy()
    for y, x in zip(*np.nonzero(edge)):
        area = np.s_[max(0, y - 1):y + 2, max(0, x - 1):x + 2]
        wide = np.s_[max(0, y - 2):y + 3, max(0, x - 2):x + 3]
        if core[area].any():
            inside = rgb[area][core[area]].mean(0)
            if rgb[y, x].mean() > back[y, x].mean() + 10 > inside.mean() + 10 \
                    and off[y, x] > 4 * tolerance:
                continue  # a highlight on the outline
        else:
            inside = rgb[wide].reshape(-1, 3)[off[wide].argmax()]
            # A strand thinner than a pixel never shows its full colour: if a
            # darker part further off explains the pixel as well, it's that.
            far = np.s_[max(0, y - 5):y + 6, max(0, x - 5):x + 6]
            darkest = rgb[far].reshape(-1, 3)[rgb[far].sum(2).argmin()]
            span = darkest - back[y, x]
            a = np.clip(((rgb[y, x] - back[y, x]) @ span) / max(span @ span, 1), 0, 1)
            if np.abs(rgb[y, x] - back[y, x] - a * span).max() < 14:
                inside = darkest
        span = inside - back[y, x]
        a = np.clip(((rgb[y, x] - back[y, x]) @ span) / max(span @ span, 1), 0, 1)
        if a > 0.92:
            continue
        alpha[y, x] = a if a > 0.05 else 0
        if a > 0.4:
            out[y, x] = np.clip(back[y, x] + (rgb[y, x] - back[y, x]) / a, 0, 255)
        else:
            out[y, x] = inside
    for py, px in components(alpha > 0, diagonal=True):
        if len(py) < 6:
            alpha[py, px] = 0
    out[alpha == 0] = 0
    result = np.dstack([out, alpha * rgba[..., 3]]).round().astype(np.uint8)
    return Image.fromarray(result, "RGBA"), (~background).sum()


def with_smoke(rgba, back, background):
    """For --smoke: thin, colourless veils open to the background stay
    see-through; the rest is solid."""
    rgb = rgba[..., :3]
    # Each pixel as the background pulled towards one grey.
    grey = np.array([140.0, 135, 145])
    span = grey - back
    amount = np.clip(((rgb - back) * span).sum(2) / np.maximum((span ** 2).sum(2), 1), 0, 1)
    miss = np.abs(rgb - back - amount[..., None] * span).max(2)
    veil = (amount < 0.75) & (miss < 24)
    reached = background
    while True:
        more = reached | (grown(reached, 3) & veil)
        if (more == reached).all():
            break
        reached = more
    solid = ~reached
    for py, px in components(solid, diagonal=True):
        if len(py) < 40:
            solid[py, px] = False
    amount[background] = 0
    alpha = np.where(solid, 1.0, amount)
    # The smoke's own colour, within reason.
    own = back + (rgb - back) / np.maximum(amount, 0.25)[..., None]
    out = np.where(solid[..., None], rgb, np.clip(own, 0, 255))
    out[alpha == 0] = 0
    result = np.dstack([out, alpha * rgba[..., 3]]).round().astype(np.uint8)
    return Image.fromarray(result, "RGBA"), solid.sum()


def save_preview(result, path):
    """`result` on dark, green and magenta side by side, small ones enlarged."""
    scale = max(1, min(4, 1000 // max(result.size)))
    big = result.resize((result.width * scale, result.height * scale), Image.NEAREST)
    sheet = Image.new("RGB", (big.width * 3, big.height))
    for i, colour in enumerate([(25, 25, 30), (0, 200, 0), (255, 0, 255)]):
        tile = Image.new("RGBA", big.size, colour + (255,))
        tile.alpha_composite(big)
        sheet.paste(tile.convert("RGB"), (i * big.width, 0))
    sheet.save(path)


def main():
    parser = argparse.ArgumentParser(
        description="Make an image's background transparent, keeping the creature solid.")
    parser.add_argument("image", type=pathlib.Path)
    parser.add_argument("-o", "--output", type=pathlib.Path,
                        help="output file (default: IMAGE-transparent.png)")
    parser.add_argument("--background", default="white", metavar="B",
                        help="a colour such as '#a7b9cf', auto (sample the edges) or pattern "
                             "(gradient panel with lighter lines), or a picture of the empty "
                             "background; default white")
    parser.add_argument("--tolerance", type=int, default=12,
                        help="with a background picture or --flat: how far off still counts as background "
                             "(default 12; about 6 for pale creatures)")
    parser.add_argument("--flat", action="store_true",
                        help="with white, auto or a colour: compare with an empty picture of that "
                             "colour; for creatures that are pale or enclose gaps")
    parser.add_argument("--smoke", action="store_true",
                        help="with a background picture or --flat: keep smoke see-through")
    parser.add_argument("--solid-inside", action=argparse.BooleanOptionalAction, default=True,
                        help="keep pale parts enclosed by the creature solid, such as teeth "
                             "(on by default; --no-solid-inside turns it off)")
    parser.add_argument("--preview", action="store_true",
                        help="also save the result enlarged on dark, green and magenta")
    parser.add_argument("--chroma", type=int, default=22,
                        help="least colour a pixel needs to count as the creature (default 22; 256: none)")
    parser.add_argument("--solid", type=float, default=0.7,
                        help="opacity from which a pixel is made fully solid (default 0.7)")
    args = parser.parse_args()

    output = args.output or args.image.with_name(args.image.stem + "-transparent.png")
    if output.resolve() == args.image.resolve():
        sys.exit("Refusing to overwrite the original; choose another -o.")
    if not 0 < args.solid <= 1:
        sys.exit("--solid must be above 0 and at most 1.")

    preview = output.with_name(output.stem + "-preview.png")
    if args.preview and preview.resolve() == args.image.resolve():
        sys.exit("The preview would overwrite the original; choose another -o.")

    image = Image.open(args.image)
    choice = args.background.lower()
    if args.flat and (choice == "pattern" or pathlib.Path(args.background).is_file()):
        sys.exit("--flat needs a plain background: white, auto or a colour.")
    if choice == "pattern":
        result, creature = remove_pattern(image)
        note = ""
    elif pathlib.Path(args.background).is_file():
        picture = Image.open(args.background).convert("RGB")
        if picture.size != image.size:
            print(f"Warning: the background picture is {picture.width}x{picture.height}, the image "
                  f"{image.width}x{image.height}; resizing it.", file=sys.stderr)
            picture = picture.resize(image.size, Image.LANCZOS)
        result, creature = remove_picture(image, picture, args.smoke, args.tolerance)
        note = ""
    else:
        if choice == "auto":
            background, close = edge_colour(image)
            print("background: #%02x%02x%02x" % background)
            if close < 0.8:
                print(f"Warning: only {close:.0%} of the edge is close to that colour, so the "
                      "background may not be plain. For a gradient panel with lines, try "
                      "--background pattern.", file=sys.stderr)
        else:
            try:
                background = ImageColor.getrgb(args.background)[:3]
            except ValueError:
                sys.exit(f"--background: {args.background!r} isn't a colour, auto, pattern or a file.")
        if args.flat:
            result, creature = remove_picture(image, Image.new("RGB", image.size, background),
                                              args.smoke, args.tolerance)
            note = ""
        else:
            result, creature, difference = make_transparent(image, args.chroma, args.solid, background,
                                                            args.solid_inside)
            name = "white" if background == WHITE else "#%02x%02x%02x" % background
            note = f"; over {name} it differs from the original by at most {difference:.1f} levels"
    result.save(output)
    if args.preview:
        save_preview(result, preview)
    alpha = np.asarray(result)[..., 3]
    total = alpha.size
    print(f"{output}: {creature / total:.0%} creature, "
          f"{(alpha == 0).sum() / total:.0%} fully transparent, "
          f"{((alpha > 0) & (alpha < 255)).sum() / total:.0%} partly{note}")


if __name__ == "__main__":
    main()
