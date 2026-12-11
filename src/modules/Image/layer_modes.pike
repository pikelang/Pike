#charset utf-8
#pike __REAL_VERSION__

// This is part of Pike. See COPYRIGHT and COPYING for details.
// Generate the layer-mode illustrations previously rendered in layers.c.

import Image;

Image render(string mode, Image circle, Image photo)
{
  Layer checkerboard = Layer(([
    "image": Image(32, 32, 160, 160, 160)
      ->box(0, 0, 15, 15, 96, 96, 96)
      ->box(16, 16, 31, 31, 96, 96, 96)->scale(0.5),
    "tiled": 1,
    "mode": "normal",
  ]));
  Layer red = Layer(([
    "image": circle->clear(255, 0, 0), "alpha": circle,
    "xoffset": 5, "yoffset": 5,
  ]));
  Layer blue = Layer(([
    "image": circle->clear(0, 0, 255), "alpha": circle,
    "xoffset": 25, "yoffset": 25,
  ]));
  Layer blue_alpha = Layer(([
    "image": circle, "alpha": circle * ({ 0, 0, 255 }),
    "xoffset": 25, "yoffset": 25,
  ]));
  Layer portrait = Layer(([ "image": photo->scale(80, 0), "mode": "normal" ]));

  Image small_circle = circle->scale(0.5);
  Layer colors = lay(({
    ([ "image": circle->clear(255, 0, 0), "alpha": circle,
       "xoffset": 5, "yoffset": 0, "mode": "add" ]),
    ([ "image": circle->clear(0, 255, 0), "alpha": circle,
       "xoffset": 25, "yoffset": 0, "mode": "add" ]),
    ([ "image": circle->clear(0, 0, 255), "alpha": circle,
       "xoffset": 15, "yoffset": 20, "mode": "add" ]),
    ([ "image": small_circle->clear(0, 0, 0), "alpha": small_circle,
       "xoffset": 0, "yoffset": 55 ]),
    ([ "image": small_circle->clear(255, 255, 255), "alpha": small_circle,
       "xoffset": 55, "yoffset": 55 ]),
  }));
  Layer colors_alpha = Layer(colors->image()->clear(255, 255, 255),
                             colors->image());

  array(array(int)) gray = ({
    ({ 255, 255, 255 }), ({ 255, 255, 255 }), ({ 0, 0, 0 }), ({ 0, 0, 0 }),
  });
  Layer lower_strips = lay(({
    Layer(Image(4, 10)->tuned_box(0, 0, 3, 8, gray)->scale(40, 80)),
    Layer(Image(40, 80)->tuned_box(0, 0, 40, 78, gray))->set_offset(40, 0),
    Layer(Image(80, 80)->tuned_box(0, 0, 80, 80, ({
      ({ 255, 0, 0 }), ({ 255, 255, 0 }), ({ 0, 0, 255 }), ({ 0, 255, 0 }),
    })))->set_offset(80, 0),
  }));

  Image scale = Image(4, 80)->tuned_box(0, 0, 40, 78, gray);
  array(Layer) strips = ({});
  for (int x = 0; x < 160; x += 40) {
    strips += ({
      Layer(scale)->set_offset(x + 2, 0),
      Layer(scale->invert())->set_offset(x + 6, 0),
      (x == 120 ? Layer(Image(26, 80, "white"), Image(26, 80)->test()) :
                  Layer(Image(26, 80)->test()))
        ->set_offset(x + 12, 0),
    });
  }
  Layer upper_strips = lay(strips);
  Layer opaque_red = lay(({ Layer(([ "fill": "white" ])), red }), 0, 0, 80, 80);
  Layer bottom = lay(({
    opaque_red,
    lay(({ red }), 0, 0, 80, 80)->set_offset(80, 0),
    lay(({ portrait }), 0, 0, 80, 80)->set_offset(160, 0),
    lay(({ portrait }), 0, 0, 80, 80)->set_offset(240, 0),
    lower_strips->set_offset(320, 0),
  }), 0, 0, 480, 80);
  Layer top = lay(({
    lay(({ blue }), 0, 0, 80, 80),
    lay(({ blue_alpha }), 0, 0, 80, 80)->set_offset(80, 0),
    lay(({ colors }), 0, 0, 80, 80)->set_offset(160, 0),
    lay(({ colors_alpha }), 0, 0, 80, 80)->set_offset(240, 0),
    upper_strips->set_offset(320, 0),
  }), 0, 0, 480, 80);
  if (mode == "top") return lay(({ checkerboard, top }))->image();
  if (mode == "bottom") return lay(({ checkerboard, bottom }))->image();

  ({ blue, blue_alpha, colors, colors_alpha, upper_strips })->set_mode(mode);
  Layer result = lay(({
    lay(({ opaque_red, blue }), 0, 0, 80, 80),
    lay(({ red, blue_alpha }), 0, 0, 80, 80)->set_offset(80, 0),
    lay(({ portrait, colors }), 0, 0, 80, 80)->set_offset(160, 0),
    lay(({ portrait, colors_alpha }), 0, 0, 80, 80)->set_offset(240, 0),
    lay(({ lower_strips, upper_strips }), 320, 0, 160, 80),
  }), 0, 0, 480, 80);
  return lay(({ checkerboard, result }))->image();
}
