// ============================================================================
// 130mm 3-INCH PETG BOX-TRUSS QUAD FRAME & CANOPY (20x20mm MINI STACK EDITION)
// Target Hardware: SpeedyBee F405 Mini BLS 35A Stack (20x20 mount, 35x35mm PCB)
//                  + Happymodel EX1404 3500KV (9x9mm mount)
// ============================================================================

$fn = 64;

/* [Render Selection] */
// Choose "frame" or "canopy" before hitting F6 to export individual STLs
part_to_render = "canopy"; // ["frame", "canopy", "both"]

/* [Master Frame Dimensions] */
wheelbase = 130.0;            // Diagonal motor-to-motor distance (mm)
arm_root_height = 9.0;        // Vertical height of arm at center hub (mm)
arm_tip_height = 7.5;         // Vertical height of arm at motor pad (mm)
arm_web_width = 4.5;          // Main vertical web width (9 solid walls @ 0.5mm nozzle)
flange_width = 7.0;           // Bed-side bottom flange width
flange_height = 2.5;          // Bottom flange thickness (mm)

/* [Anti-Twist Perimeter Struts] */
enable_perimeter_struts = true;
strut_width = 2.5;            // 5 solid walls @ 0.5mm nozzle
strut_height = 4.0;           // Bed-side height connecting adjacent motor pads

/* [Motor Mounts (Happymodel EX1404 3500KV)] */
motor_pad_dia = 17.8;         // Matches EX1404 bell diameter
motor_pad_thick = 4.5;        // Solid PETG thickness for M2x6mm screws
motor_bolt_circle = 9.0;      // 9x9mm M2 mounting pattern
motor_screw_dia = 2.2;        // M2 clearance hole
motor_cbore_dia = 4.2;        // Bottom counterbore for M2 button head
motor_cbore_depth = 1.0;      // Counterbore depth
motor_shaft_hole = 5.0;       // Center relief for shaft & c-clip

/* [Center Hub & 20x20mm FC Stack (SpeedyBee F405 Mini 35A)] */
fc_mount_spacing = 20.0;      // 20.0 x 20.0mm M2 mounting pattern
hub_size = 36.0;              // Outer width of central structural box (supports 35x35 ESC)
hub_floor_thick = 3.0;        // Thickness of bottom center plate
boss_od = 6.2;                // Outer diameter of M2 insert pillars
boss_height = 11.5;           // Total Z height from bed (2.5mm above 9mm arm roots)
insert_id = 3.2;              // Hole for M2x3x3.2mm knurled brass heat-set insert
insert_depth = 5.5;           // Depth for heat-set insert

/* [Battery Strap Slot] */
strap_width = 12.0;           // Clearance for 10mm Kevlar strap
strap_thick = 2.5;            // Height of tunnel pass-through
strap_z_offset = 3.5;         // Sits right above the 3mm floor

// Derived Geometry
motor_radius = wheelbase / 2;
motor_xy = motor_radius * cos(45); // ~45.96mm from center in X and Y

// ============================================================================
// MAIN RENDER CONTROLLER
// ============================================================================

if (part_to_render == "frame") {
    base_frame();
} else if (part_to_render == "canopy") {
    canopy_pod();
} else if (part_to_render == "both") {
    base_frame();
    color("Orange", 0.85) translate([0, 0, boss_height + 15.2]) canopy_pod();
}

// ============================================================================
// MODULE: BASE FRAME (20x20 STACK OPTIMIZED)
// ============================================================================
module base_frame() {
    difference() {
        union() {
            // 1. Four Tapered Inverted T-Beam Arms
            for (angle = [45, 135, 225, 315]) {
                rotate([0, 0, angle]) t_beam_arm();
            }

            // 2. Outer Anti-Twist Perimeter Box Struts
            if (enable_perimeter_struts) {
                for (angle = [0, 90, 180, 270]) {
                    rotate([0, 0, angle])
                    hull() {
                        translate([motor_xy, -motor_xy, 0])
                            cylinder(d=strut_width, h=strut_height);
                        translate([motor_xy, motor_xy, 0])
                            cylinder(d=strut_width, h=strut_height);
                    }
                }
            }

            // 3. Four Motor Pads
            for (x_dir = [-1, 1], y_dir = [-1, 1]) {
                translate([x_dir * motor_xy, y_dir * motor_xy, 0])
                    cylinder(d=motor_pad_dia, h=arm_tip_height);
            }

            // 4. Central Hub Floor & Root Reinforcement Web
            hull() {
                for (x_dir = [-1, 1], y_dir = [-1, 1]) {
                    translate([x_dir * (hub_size/2 - 4), y_dir * (hub_size/2 - 4), 0])
                        cylinder(r=4, h=hub_floor_thick);
                }
            }
            // Structural perimeter box tying the 4 arm roots together (up to 9.0mm)
            hull() {
                for (x_dir = [-1, 1], y_dir = [-1, 1]) {
                    translate([x_dir * 13.5, y_dir * 13.5, 0])
                        cylinder(d=5.0, h=arm_root_height);
                }
            }

            // 5. Four 20x20mm Standoff Bosses (Rising to Z=11.5mm for 35x35mm ESC clearance)
            for (x_dir = [-1, 1], y_dir = [-1, 1]) {
                hull() {
                    translate([x_dir * (fc_mount_spacing/2), y_dir * (fc_mount_spacing/2), 0])
                        cylinder(d=boss_od, h=boss_height);
                    // Blend base of pillar into the 9mm hub wall for lateral shear strength
                    translate([x_dir * 12.5, y_dir * 12.5, 0])
                        cylinder(d=4.5, h=arm_root_height);
                }
            }
        }

        // ---------------- SUBTRACTIONS (CUTOUTS & HOLES) ----------------

        // A. Hollow out the central airflow bay between the 20x20 bosses (above 3mm floor)
        translate([0, 0, hub_floor_thick])
            linear_extrude(height = boss_height + 2)
                offset(r = 2) offset(r = -2)
                    square([fc_mount_spacing - 4.5, fc_mount_spacing - 4.5], center=true);

        // B. Center Airflow / Weight-Saving Diamond Cutout in Floor
        translate([0, 0, -0.5])
            rotate([0, 0, 45])
                linear_extrude(height = hub_floor_thick + 1.5)
                    offset(r = 2) offset(r = -2)
                        square([13, 13], center=true);

        // C. Battery Strap Pass-Through Tunnel (Front-to-Back and Left-to-Right)
        for (rot = [0, 90]) {
            rotate([0, 0, rot])
                translate([0, 0, strap_z_offset + strap_thick/2])
                    cube([hub_size + 20, strap_width, strap_thick], center=true);
        }

        // D. 20x20mm FC Heat-Set Insert Holes & M2 Through-Holes
        for (x_dir = [-1, 1], y_dir = [-1, 1]) {
            translate([x_dir * (fc_mount_spacing/2), y_dir * (fc_mount_spacing/2), 0]) {
                // Top heat-set insert pocket (3.2mm ID x 5.5mm deep)
                translate([0, 0, boss_height - insert_depth])
                    cylinder(d=insert_id, h=insert_depth + 0.5);
                // Bottom M2 screw pass-through clearance
                translate([0, 0, -0.5])
                    cylinder(d=motor_screw_dia, h=boss_height);
            }
        }

        // E. Motor Pad Holes, Counterbores & Upper Bell Step
        for (x_dir = [-1, 1], y_dir = [-1, 1]) {
            translate([x_dir * motor_xy, y_dir * motor_xy, 0]) {
                translate([0, 0, motor_pad_thick])
                    cylinder(d=motor_pad_dia + 1, h=arm_tip_height);
                translate([0, 0, -0.5])
                    cylinder(d=motor_shaft_hole, h=arm_tip_height + 1);

                for (m_angle = [45, 135, 225, 315]) {
                    rotate([0, 0, m_angle])
                    translate([motor_bolt_circle/2, 0, 0]) {
                        translate([0, 0, -0.5])
                            cylinder(d=motor_screw_dia, h=arm_tip_height + 1);
                        translate([0, 0, -0.1])
                            cylinder(d=motor_cbore_dia, h=motor_cbore_depth + 0.1);
                    }
                }
            }
        }
    }
}

// ============================================================================
// MODULE: INVERTED T-BEAM ARM
// ============================================================================
module t_beam_arm() {
    hull() {
        cylinder(d=flange_width + 4, h=flange_height);
        translate([motor_radius, 0, 0])
            cylinder(d=flange_width, h=flange_height);
    }
    hull() {
        cylinder(d=arm_web_width + 3, h=arm_root_height);
        translate([motor_radius, 0, 0])
            cylinder(d=arm_web_width, h=arm_tip_height);
    }
}

// ============================================================================
// MODULE: MODULAR FPV-READY CANOPY (20x20mm STACK PATTERN)
// ============================================================================
module canopy_pod() {
    cam_gap = 14.2; // Standard 14x14mm Nano FPV Camera width + clearance
    pod_wall = 2.0;

    difference() {
        union() {
            // 1. Base Mounting Ears (Matches 20.0x20.0mm FC stack)
            for (x_dir = [-1, 1], y_dir = [-1, 1]) {
                hull() {
                    translate([x_dir * (fc_mount_spacing/2), y_dir * (fc_mount_spacing/2), 0])
                        cylinder(d=6.0, h=2.5);
                    translate([x_dir * 7.5, y_dir * 7.5, 0])
                        cylinder(d=5.0, h=2.5);
                }
            }

            // 2. Perimeter Frame Ring
            difference() {
                hull() {
                    for (x_dir = [-1, 1], y_dir = [-1, 1]) {
                        translate([x_dir * (fc_mount_spacing/2), y_dir * (fc_mount_spacing/2), 0])
                            cylinder(d=6.0, h=2.5);
                    }
                }
                translate([0, 0, -0.5])
                    hull() {
                        for (x_dir = [-1, 1], y_dir = [-1, 1]) {
                            translate([x_dir * (fc_mount_spacing/2 - 3), y_dir * (fc_mount_spacing/2 - 3), 0])
                                cylinder(d=3.5, h=4.0);
                        }
                    }
            }

            // 3. Future 14mm Nano Camera Side Plates (With 25-deg tilt arc)
            for (x_side = [-1, 1]) {
                hull() {
                    translate([x_side * (cam_gap/2 + pod_wall/2), -8, 1.25])
                        cube([pod_wall, 10, 2.5], center=true);
                    translate([x_side * (cam_gap/2 + pod_wall/2), -7, 14])
                        rotate([0, 90, 0])
                            cylinder(d=6.0, h=pod_wall, center=true);
                }
                hull() {
                    translate([x_side * (cam_gap/2 + pod_wall/2), -3, 15])
                        sphere(d=pod_wall + 0.5);
                    translate([x_side * (cam_gap/2 + pod_wall/2), 8, 2.5])
                        cylinder(d=pod_wall + 0.5, h=1);
                }
            }

            // Top Crossbar Bridge
            hull() {
                translate([-(cam_gap/2 + pod_wall/2), -3, 15]) sphere(d=3.0);
                translate([ (cam_gap/2 + pod_wall/2), -3, 15]) sphere(d=3.0);
            }

            // 4. Rear ELRS T-Antenna Zip-Tie Tail
            hull() {
                translate([-6, fc_mount_spacing/2, 0]) cylinder(d=4, h=3.0);
                translate([ 6, fc_mount_spacing/2, 0]) cylinder(d=4, h=3.0);
                translate([-8, fc_mount_spacing/2 + 8, 0]) cylinder(d=4, h=3.0);
                translate([ 8, fc_mount_spacing/2 + 8, 0]) cylinder(d=4, h=3.0);
            }
        }

        // ---------------- CANOPY SUBTRACTIONS ----------------

        // 20x20mm M2 Stack Mounting Holes
        for (x_dir = [-1, 1], y_dir = [-1, 1]) {
            translate([x_dir * (fc_mount_spacing/2), y_dir * (fc_mount_spacing/2), -0.5])
                cylinder(d=2.3, h=5.0);
        }

        // 2.0mm Nano Camera Pivot Screw Holes
        translate([0, -7, 14])
            rotate([0, 90, 0])
                cylinder(d=2.1, h=cam_gap + 10, center=true);

        // Rear Zip-Tie Slots for Happymodel EP1 T-Antenna
        for (x_slot = [-4, 4]) {
            translate([x_slot, fc_mount_spacing/2 + 4, 1.5])
                cube([2.8, 4.0, 5.0], center=true);
        }
    }
}