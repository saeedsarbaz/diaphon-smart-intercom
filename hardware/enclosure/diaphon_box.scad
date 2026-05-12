// Diaphon ESP32 enclosure - V1 perfboard model
// Board measured from photo/user note: 150 mm x 90 mm perfboard.
//
// Coordinate system for placing real holes:
// - PCB origin is the bottom-left corner when looking at the component side.
// - X goes left -> right across the 150 mm length.
// - Y goes bottom -> top across the 90 mm width.
// - Do not use the printed A/B/C/D perfboard coordinates for the big mounting
//   holes; those holes are in the outside border. Measure mounting holes from
//   the physical PCB edges in millimeters.
// Send coordinates like "WiFi LED center = x 145, y 18" and update the arrays
// below to put the side holes exactly where they belong.

$fn = 48;

// Export selector:
// - "both" shows base and lid side by side for checking.
// - "base" exports only the wall-mounted back/base part.
// - "lid" exports only the front cover/lid part.
part = "both";

show_pcb_preview = true; // set false before exporting a clean STL if desired

pcb_l = 150;
pcb_w = 90;
pcb_t = 1.6;

component_top_h = 30;     // highest component above PCB is under 30 mm
component_bottom_h = 10;  // underside/back clearance requested: about 10 mm
wall = 3;
floor_h = 3;
lid_h = 3;
lid_lip_h = 4;
lid_lip_t = 2;
lid_lip_clearance = 0.6;
lid_total_h = lid_h + lid_lip_h;

// Usable solder-hole grid measured from the actual board.
// User measurements:
// - long grid first A to last B: 13.7 cm = 137 mm
// - short grid first A to last A: 8.3 cm = 83 mm
// - short side count: 33 holes
// - hole diameter: 0.2 cm = 2 mm
//
// 33 holes over 83 mm means about 2.59 mm pitch, close to standard 2.54 mm.
// Use 2.54 mm pitch for the model and keep the measured grid length/width.
perf_grid_l = 137;
perf_grid_w = 83;
perf_pitch = 2.54;
perf_hole_d = 2.0;
perf_cols = round(perf_grid_l / perf_pitch) + 1; // about 55 holes
perf_rows = 33;
perf_x0 = (pcb_l - perf_grid_l) / 2;
perf_y0 = (pcb_w - perf_grid_w) / 2;

// Extra room on the right side is the side wiring section for inputs.
clearance_left = 10;
clearance_right = 20;
clearance_front = 12;
clearance_back = 12;
inside_l = pcb_l + clearance_left + clearance_right;
inside_w = pcb_w + clearance_front + clearance_back;
inside_h = component_bottom_h + pcb_t + component_top_h + 8;
outer_l = inside_l + 2 * wall;
outer_w = inside_w + 2 * wall;

// PCB position inside the box.
pcb_x = wall + clearance_left;
pcb_y = wall + clearance_front;
pcb_z = floor_h + component_bottom_h;

// Big perfboard mounting holes. These are outside the printed A/B/C/D grid.
// User measured 2 mm from the board edge and 3 mm diameter. Interpreting that
// as 2 mm edge clearance gives a 3.5 mm center offset from the physical edge.
pcb_mount_edge_clearance = 2;
pcb_mount_hole_actual_d = 3;
pcb_mount_center_offset = pcb_mount_edge_clearance + pcb_mount_hole_actual_d / 2;
pcb_mount_holes = [
  [pcb_mount_center_offset, pcb_mount_center_offset],
  [pcb_l - pcb_mount_center_offset, pcb_mount_center_offset],
  [pcb_mount_center_offset, pcb_w - pcb_mount_center_offset],
  [pcb_l - pcb_mount_center_offset, pcb_w - pcb_mount_center_offset]
];
pcb_hole_d = 3.0;
standoff_d = 8;
standoff_h = pcb_z - floor_h;

lid_screw_d = 3.2;
lid_post_d = 8;
lid_screw_margin = 8;

// Wall installation keyholes through the back/floor surface.
// They sit in the left/right side strips, outside the PCB area, so the board
// does not cover the screw access.
wall_mount_screw_d = 4.2;
wall_mount_head_d = 9.0;
wall_mount_slot_len = 12;
wall_mount_inset_x = 18;
wall_mount_positions = [
  [wall_mount_inset_x, outer_w / 2],
  [outer_l - wall_mount_inset_x, outer_w / 2]
];

// Measured/estimated component zones on the PCB, in physical mm from the PCB
// bottom-left corner. These are easier to revise than hard-coded cutouts.
top_usb_x1 = 15;
top_usb_x2 = 43;
terminal_x1 = 49;
terminal_x2 = 100;
buzzer_x1 = 70;
buzzer_x2 = 85;
buzzer_y1 = 30;
buzzer_y2 = 40;
led_x1 = 10;
led_x2 = 35;
led_y1 = 5;
led_y2 = 15;

// Side cutouts. Top wall is the board side with USB-C and diaphone inputs.
usb_cut_w = (top_usb_x2 - top_usb_x1) + 10;
usb_cut_h = 12;
usb_cut_x = pcb_x + (top_usb_x1 + top_usb_x2) / 2;

terminal_cut_w = (terminal_x2 - terminal_x1) + 10;
terminal_cut_h = 18;
terminal_cut_x = pcb_x + (terminal_x1 + terminal_x2) / 2;

led_d = 5.2;
buzzer_hole_d = 2.2;
heat_vent_hole_d = 2.0;
side_wire_cutout = true;
side_wire_cut_w = 38;
side_wire_cut_h = 18;
side_wire_cut_y = pcb_y + pcb_w - 24;

// Top/lid service panel. This unified panel contains LED holes, heat-sensor
// vent holes, and buzzer sound holes. No LED/buzzer holes are cut in side walls.
top_panel_pad = 5;
top_panel_x1 = pcb_x + led_x1 - top_panel_pad;
top_panel_y1 = pcb_y + led_y1 - top_panel_pad;
top_panel_x2 = pcb_x + buzzer_x2 + top_panel_pad;
top_panel_y2 = pcb_y + buzzer_y2 + top_panel_pad;
top_panel_recess_depth = 0.8;

wifi_led_x = pcb_x + led_x1 + 6;
ring_led_x = pcb_x + led_x1 + 18;
status_heat_x = pcb_x + led_x2 + 14;
status_y = pcb_y + (led_y1 + led_y2) / 2;
buzzer_x = pcb_x + (buzzer_x1 + buzzer_x2) / 2;
buzzer_y = pcb_y + (buzzer_y1 + buzzer_y2) / 2;

module rounded_cube(size, r = 1) {
  // Small-radius rounded XY rectangle, flat Z.
  hull() {
    for (x = [r, size[0] - r]) {
      for (y = [r, size[1] - r]) {
        translate([x, y, 0]) cylinder(r = r, h = size[2]);
      }
    }
  }
}

module pcb_to_box(p) {
  translate([pcb_x + p[0], pcb_y + p[1], p[2]]) children();
}

module base_box() {
  difference() {
    rounded_cube([inside_l + 2 * wall, inside_w + 2 * wall, inside_h + floor_h], 2);

    translate([wall, wall, floor_h])
      cube([inside_l, inside_w, inside_h + 1]);

    // Top wall: terminal block access.
    translate([terminal_cut_x - terminal_cut_w / 2, inside_w + wall - 1, floor_h + 13])
      cube([terminal_cut_w, wall + 2, terminal_cut_h]);

    // Top wall: ESP32 USB access.
    translate([usb_cut_x - usb_cut_w / 2, inside_w + wall - 1, floor_h + 15])
      cube([usb_cut_w, wall + 2, usb_cut_h]);

    // Right wall: side wire section for input wiring.
    if (side_wire_cutout) {
      translate([inside_l + wall - 1, side_wire_cut_y - side_wire_cut_w / 2, floor_h + 13])
        cube([wall + 2, side_wire_cut_w, side_wire_cut_h]);
    }

    // Bottom vent slots under the PCB.
    for (x = [pcb_x + 20:12:pcb_x + pcb_l - 20]) {
      translate([x, pcb_y + 12, -1])
        cube([6, pcb_w - 24, floor_h + 2]);
    }

    // Back/floor wall-mount keyholes.
    for (p = wall_mount_positions) {
      wall_mount_keyhole_cut(p);
    }
  }

  lid_posts();
  pcb_standoffs();

  if (show_pcb_preview) {
    pcb_preview();
  }
}

module lid_posts() {
  positions = [
    [lid_screw_margin, lid_screw_margin],
    [inside_l + 2 * wall - lid_screw_margin, lid_screw_margin],
    [lid_screw_margin, inside_w + 2 * wall - lid_screw_margin],
    [inside_l + 2 * wall - lid_screw_margin, inside_w + 2 * wall - lid_screw_margin]
  ];

  for (p = positions) {
    translate([p[0], p[1], floor_h])
      difference() {
        cylinder(d = lid_post_d, h = inside_h - 2);
        translate([0, 0, -1])
          cylinder(d = lid_screw_d, h = inside_h);
      }
  }
}

module pcb_standoffs() {
  for (h = pcb_mount_holes) {
    translate([pcb_x + h[0], pcb_y + h[1], floor_h])
      difference() {
        cylinder(d = standoff_d, h = standoff_h);
        translate([0, 0, -1])
          cylinder(d = pcb_hole_d, h = standoff_h + 2);
      }
  }
}

module pcb_preview() {
  color([0, 0.45, 0, 0.35])
    translate([pcb_x, pcb_y, pcb_z])
      cube([pcb_l, pcb_w, pcb_t]);

  // Measured working zones on the PCB. These are previews only.
  color([0.1, 0.35, 1, 0.35])
    pcb_zone(top_usb_x1, 75, top_usb_x2, 90, 0.6);       // USB-C zone
  color([1, 0.7, 0.05, 0.35])
    pcb_zone(terminal_x1, 72, terminal_x2, 90, 0.7);     // diaphone input zone
  color([1, 0.1, 0.1, 0.35])
    pcb_zone(buzzer_x1, buzzer_y1, buzzer_x2, buzzer_y2, 0.8);
  color([0.1, 1, 0.1, 0.35])
    pcb_zone(led_x1, led_y1, led_x2, led_y2, 0.9);

  // Usable solder-hole grid preview.
  color([0.9, 0.9, 0.9, 0.8]) {
    for (c = [0:perf_cols - 1]) {
      for (r = [0:perf_rows - 1]) {
        translate([
          pcb_x + perf_x0 + c * perf_pitch,
          pcb_y + perf_y0 + r * perf_pitch,
          pcb_z + pcb_t
        ])
          cylinder(d = perf_hole_d, h = 0.4);
      }
    }
  }

  // Physical millimeter coordinate ticks every 10 mm on PCB edges.
  color([1, 1, 1, 0.7]) {
    for (x = [0:10:pcb_l]) {
      translate([pcb_x + x, pcb_y, pcb_z + pcb_t])
        cube([0.5, 4, 0.5]);
    }
    for (y = [0:10:pcb_w]) {
      translate([pcb_x, pcb_y + y, pcb_z + pcb_t])
        cube([4, 0.5, 0.5]);
    }
  }
}

module pcb_zone(x1, y1, x2, y2, dz) {
  translate([pcb_x + x1, pcb_y + y1, pcb_z + pcb_t + dz])
    cube([x2 - x1, y2 - y1, 0.6]);
}

module wall_mount_keyhole_cut(p) {
  // Screw shaft slot.
  translate([p[0] - wall_mount_screw_d / 2, p[1] - wall_mount_slot_len / 2, -1])
    cube([wall_mount_screw_d, wall_mount_slot_len, floor_h + 2]);

  // Tight screw shaft circle.
  translate([p[0], p[1] - wall_mount_slot_len / 2, -1])
    cylinder(d = wall_mount_screw_d, h = floor_h + 2);

  // Larger head entry circle.
  translate([p[0], p[1] + wall_mount_slot_len / 2, -1])
    cylinder(d = wall_mount_head_d, h = floor_h + 2);
}

module top_service_panel_cutouts() {
  // Unified shallow top panel recess on the visible outside face. Print the lid
  // with this face on the bed and the inner alignment lip facing upward.
  translate([top_panel_x1, top_panel_y1, -0.1])
    cube([
      top_panel_x2 - top_panel_x1,
      top_panel_y2 - top_panel_y1,
      top_panel_recess_depth + 0.2
    ]);

  // WiFi and ring LED through-holes on upper surface.
  translate([wifi_led_x, status_y, -1])
    cylinder(d = led_d, h = lid_total_h + 2);
  translate([ring_led_x, status_y, -1])
    cylinder(d = led_d, h = lid_total_h + 2);

  // Heat-sensor / air sampling vent holes on upper surface.
  for (dx = [-3, 3]) {
    for (dy = [-3, 3]) {
      translate([status_heat_x + dx, status_y + dy, -1])
        cylinder(d = heat_vent_hole_d, h = lid_total_h + 2);
    }
  }

  // Buzzer sound holes on upper surface.
  for (x = [-2:2]) {
    for (y = [-1:1]) {
      translate([buzzer_x + x * 5, buzzer_y + y * 5, -1])
        cylinder(d = buzzer_hole_d, h = lid_total_h + 2);
    }
  }
}

module lid() {
  difference() {
    union() {
      rounded_cube([outer_l, outer_w, lid_h], 2);
      lid_inner_lip();
    }
    top_service_panel_cutouts();
    positions = [
      [lid_screw_margin, lid_screw_margin],
      [inside_l + 2 * wall - lid_screw_margin, lid_screw_margin],
      [lid_screw_margin, inside_w + 2 * wall - lid_screw_margin],
      [inside_l + 2 * wall - lid_screw_margin, inside_w + 2 * wall - lid_screw_margin]
    ];
    for (p = positions) {
      translate([p[0], p[1], -1])
        cylinder(d = lid_screw_d, h = lid_total_h + 2);
    }
  }
}

module lid_inner_lip() {
  // Thin inset rim that slides into the base opening and helps align the cover.
  translate([wall + lid_lip_clearance, wall + lid_lip_clearance, lid_h])
    difference() {
      rounded_cube([
        inside_l - 2 * lid_lip_clearance,
        inside_w - 2 * lid_lip_clearance,
        lid_lip_h
      ], 1);
      translate([lid_lip_t, lid_lip_t, -1])
        rounded_cube([
          inside_l - 2 * lid_lip_clearance - 2 * lid_lip_t,
          inside_w - 2 * lid_lip_clearance - 2 * lid_lip_t,
          lid_lip_h + 2
        ], 1);
    }
}

if (part == "base") {
  base_box();
} else if (part == "lid") {
  lid();
} else {
  base_box();
  translate([0, outer_w + 15, 0])
    lid();
}
