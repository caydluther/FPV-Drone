 // ============================================================================
// STANDALONE ESP32-S3 + ELRS TX BOX (USB-C CABLE / WIRELESS GROUND STATION)
// - Sealed flat bottom floor (no rigid coupler hole needed)
// - XIAO ESP32-S3 mounts flat on floor with direct side USB-C port access
// - Restored Lid Alignment Lip + 100% Support-Free 45-deg cutouts
// ============================================================================

$fn = 64;

/* [Render Selection] */
part_to_render = "both"; // ["body", "lid", "both"]

/* [Hardware Sizing (Matches Your M2x3x3mm Inserts)] */
insert_hole_dia = 3.3;   // 3.3mm bore for M2x3x3mm (3.2mm OD) brass inserts
lid_screw_dia   = 2.3;   // 2.3mm for M2 screws (2.7 for M2.5)
lid_screw_cap_dia = 3.7; // M2 socket head cap screw size (for flush installation)
lid_screw_cap_depth = 1.8;  // M2 socket head cap screw depth

/* [Compact Flat-Layout Enclosure Dimensions] */
box_width  = 60.0;       // X: Length (fits XIAO + wiring + battery cleanly)
box_depth  = 40.0;       // Y: Width (fits 25mm battery + XIAO side-by-side)
box_height = 20.0;       // Z: Slimmer 16mm profile! (Down from 24mm)
wall       = 2.0;        // 4 solid perimeters @ 0.5mm nozzle

/* [Internal Component Dimensions] */
xiao_w = 18.0;           // Seeed XIAO ESP32-S3 width (17.5mm + tolerance)
xiao_l = 22;           // XIAO length (21.0mm + tolerance)
switch_slot_w = 7;     // E-Switch EG1218 SPDT slide switch slot width
switch_slot_h = 5;     // Slide switch actuator slot height

// ============================================================================
// MAIN RENDER CONTROLLER (100% FLAT ON Z=0 PRINT BED)
// ============================================================================

if (part_to_render == "body") {
    dongle_body();
} else if (part_to_render == "lid") {
    dongle_lid();
} else if (part_to_render == "both") {
    dongle_body();
    translate([0, box_depth + 10, 0])
        dongle_lid();
}

// ============================================================================
// MODULE: SLIM STANDALONE BODY (Sealed Floor, Flat XIAO Cradle, 0 Supports)
// ============================================================================
module dongle_body() {
    ant_z = box_height - 2.5;
    xiao_y_offset = 0;
    //-box_depth/2 + wall + xiao_w/2 + 1.5; // Hugs rear wall

    difference() {
        union() {
            // 1. Main Sealed-Bottom Electronics Box (16mm slim profile)
            rounded_box(box_width, box_depth, box_height, 3.0);

            // 2. External T-Antenna Holder on Front Wall (45-deg self-supporting base)
            hull() {
                translate([0, box_depth/2 + 3.9, ant_z])
                    rotate([0, 90, 0])
                        cylinder(d=7.5, h=20.0, center=true);
                translate([0, box_depth/2 - 0.5, ant_z - 4.5])
                    cube([20.0, 1.0, 1.0], center=true);
            }
        }

        // A. Main Internal Electronics Cavity
        translate([0, 0, wall])
            rounded_box(box_width - wall*2, box_depth - wall*2, box_height + 1, 1.5);

        // B. Left Wall USB-C Cable Port Cutout (Aligned with flat-mounted XIAO)
        translate([-box_width/1.99, xiao_y_offset, wall + 3.5])
            rotate([90,0,90])
                scale([1.1,1.1,1.1])
                    rounded_box(8.94, 3.26, wall+1, 1.2); 
        
        // C. Right Wall Cutout for E-Switch EG1218 Slide Switch
        translate([box_width/2.2, 0, box_height/2])
            rotate([0,90,0])
                rounded_box(switch_slot_h, switch_slot_w,wall*3, 1.2);

        // D. Top-Edge Coax Exit Notch (Open at top rim = zero overhang)
        translate([0, box_depth/2, box_height - 1.0])
            cube([3.5, wall*3, 5], center=true);

        // E. T-Antenna Horizontal Snap Channel & Top Throat on Front Cradle
        translate([0, box_depth/2 + 3.9, ant_z])
            rotate([0, 90, 0])
                cylinder(d=5, h=22.0, center=true);
        translate([0, box_depth/2 + 3.9, ant_z + 2.0])
            cube([28.0, 3.8, 4.0], center=true);
    }

    // 3. Internal Corner Bosses for Lid M2 Heat-Set Inserts
    for (x_dir = [-1, 1], y_dir = [-1, 1]) {
        translate([x_dir * (box_width/2 - 3.5), y_dir * (box_depth/2 - 3.5), wall]) {
            difference() {
                cylinder(d=5.8, h=box_height - wall);
                translate([0, 0, box_height - wall - 4.5])
                    cylinder(d=insert_hole_dia, h=5.0);
            }
        }
    }

    // 4. Flat Floor Cradle Rails for Seeed XIAO ESP32-S3 (Locks XIAO behind USB-C port)
    // Leaves USB-C port flush against left wall cutout
    translate([-box_width/2 + wall + xiao_l/2, xiao_y_offset, wall]) {
        // Front and rear low-profile retention rails
        for (y_rail = [-1, 1]) {
            translate([0, y_rail * (xiao_w/2 + 0.8), 2.0])
                cube([xiao_l, 1.6, 3.5], center=true);
        }
        // Backstop block behind XIAO so plugging in a USB-C cable doesn't push it inward!
        translate([xiao_l/2 + 1.0, 0, 2.0])
            cube([2.0, xiao_w - 8.0, 4.0], center=true);
    }
}

// ============================================================================
// MODULE: TOP LID WITH RESTORED ALIGNMENT LIP (Prints Flat on Z=0, 0 Supports)
// ============================================================================
module dongle_lid() {
    lip_h = 1.8;
    tol = 0.25;
    lid_wall = wall+lid_screw_cap_depth;

    difference() {
        union() {
            // 1. Flat Exterior Lid Plate
            rounded_box(box_width, box_depth, lid_wall, 3.0);

            // 2. Restored Inner Recessed Alignment Lip
            translate([0, 0, lid_wall])
                rounded_box(box_width - wall*2 - tol*2, box_depth - wall*2 - tol*2, lip_h, 1.5);
        }

        // A. Hollow out center of the alignment lip
        translate([0, 0, lid_wall + 0.01])
            rounded_box(box_width - wall*4, box_depth - wall*4, lip_h + 1.0, 1.0);

        // B. Corner Relief Cutouts in Alignment Lip to clear the 4 M2 Bosses
        for (x_dir = [-1, 1], y_dir = [-1, 1]) {
            translate([x_dir * (box_width/2 - 3.5), y_dir * (box_depth/2 - 3.5), lid_wall])
                cylinder(d=8, h=lip_h + 1.0);
        }

        // C. 4x M2 Screw Clearance Holes and Recessed Capped Screw Head Holes
        for (x_dir = [-1, 1], y_dir = [-1, 1]) {
            translate([x_dir * (box_width/2 - 3.5), y_dir * (box_depth/2 - 3.5), -0.5])
                cylinder(d=lid_screw_dia, h=wall + lip_h + 2.0);
            translate([x_dir * (box_width/2 - 3.5), y_dir * (box_depth/2 - 3.5), -tol])
                cylinder(d=lid_screw_cap_dia+tol, h=lid_screw_cap_depth+tol);
        }

        // D. Coax Clearance Notch in Front Edge of Alignment Lip
        translate([0, box_depth/2 - wall, lid_wall + lip_h/2])
            cube([4.0, wall*2, lip_h + 1.0], center=true);

        // E. Top Ventilation Slots (Vertical through-cuts = zero overhangs)
        for (x_vent = [-12, -6, 0, 6, 12]) {
            translate([x_vent, 0, -0.5])
                hull() {
                    translate([0, -6, 0]) cylinder(d=2.0, h=lid_wall + 2);
                    translate([0,  6, 0]) cylinder(d=2.0, h=lid_wall + 2);
                }
        }
    }
}

// ============================================================================
// HELPERS: ROUNDED BOX & 45-DEG SELF-SUPPORTING SIDE SLOT
// ============================================================================
module rounded_box(w, d, h, r) {
    hull() {
        for (x = [-w/2 + r, w/2 - r], y = [-d/2 + r, d/2 - r]) {
            translate([x, y, 0])
                cylinder(r=r, h=h);
        }
    }
}

module self_supporting_slot_x(depth_x, width_y, height_z) {
    hull() {
        cube([depth_x, width_y, height_z], center=true);
        translate([0, 0, height_z/2 + width_y/4])
            rotate([0, 90, 0])
                cylinder(d=1.0, h=depth_x, center=true);
    }
}