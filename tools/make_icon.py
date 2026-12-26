from pathlib import Path

from PIL import Image, ImageDraw


SIZE = 1024
image = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))

# A high-contrast monochrome tile with a five-bar waveform mark.
mask = Image.new("L", (SIZE, SIZE), 0)
ImageDraw.Draw(mask).rounded_rectangle((48, 48, SIZE - 48, SIZE - 48), 224, fill=255)

tile = Image.new("RGBA", (SIZE, SIZE))
pixels = tile.load()
for y in range(SIZE):
    progress = max(0.0, min(1.0, (y - 48) / (SIZE - 96)))
    level = round(12 + 34 * progress)
    color = (level, level, level, 255)
    for x in range(SIZE):
        pixels[x, y] = color
image.alpha_composite(Image.composite(tile, Image.new("RGBA", (SIZE, SIZE)), mask))

draw = ImageDraw.Draw(image)
heights = (250, 470, 730, 520, 290)
colors = (
    (184, 184, 184, 255),
    (224, 224, 224, 255),
    (255, 255, 255, 255),
    (224, 224, 224, 255),
    (184, 184, 184, 255),
)
bar_width = 104
gap = 50
total_width = len(heights) * bar_width + (len(heights) - 1) * gap
left = (SIZE - total_width) // 2
baseline = 820
for index, (height, color) in enumerate(zip(heights, colors)):
    x = left + index * (bar_width + gap)
    draw.rounded_rectangle(
        (x, baseline - height, x + bar_width, baseline),
        radius=bar_width // 2,
        fill=color,
    )

destination = Path(__file__).resolve().parents[1] / "resources" / "app.ico"
image.save(
    destination,
    format="ICO",
    sizes=((16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)),
)
print(destination)
