# Enclosure

3D printable enclosure files for the module/perfboard build.

Included:

```text
diaphon_box.scad
diaphon_front_lid.stl
diaphon_base_wall_back.stl
diaphon_front_lid.3mf
diaphon_base_wall_back.3mf
diaphon_3d_preview.svg
```

The OpenSCAD file is the source. Adjust dimensions after your exact module
layout is fixed.

Print notes:

- Keep relay/intercom wiring separated from ESP32 GPIO wiring.
- Leave USB accessible for first production weeks.
- Add strain relief for intercom wires.
- Keep buzzer, WiFi LED, and ring LED visible/audible.

