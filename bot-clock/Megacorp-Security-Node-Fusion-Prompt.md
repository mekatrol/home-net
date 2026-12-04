# Megacorp Security Node — reusable Fusion 360 prompt

Use the Fusion 360 API/MCP bridge to build a five-part, support-free FDM enclosure for a Raspberry Pi 2 Model B stacked with a Jaycar XC9022 2.8-inch resistive touchscreen. Build in the intended active Fusion document. Use a parametric Hybrid design if an empty Part Design needs to support multiple components.

## Inspect and establish datums

- Query the active document, root component, solid and mesh bodies, occurrences, and transforms. If the correct hardware is present, measure its root-space bounds, orientation, mounting pattern, glass surface and active area, and connector locations. Preserve the hardware geometry.
- If the document is empty, proceed immediately. Create separate nominal reference components for the Pi and XC9022 with a rounded PCB, mounting holes, connector and underside envelopes, shield PCB, GPIO header, glass envelope, and active-area datum. If unrelated geometry exists, establish the intended target before modifying it.
- Use millimetres. Put the left, lower corner of the Pi PCB at X0 Y0, with the underside at Z0. +X goes toward the Ethernet and USB end, +Y toward the GPIO edge, and +Z toward the screen. Record assumptions alongside the named parameters.
- Use an 85.0 × 56.0 mm Pi PCB with R3 corners and a nominal 1.6 mm thickness. Hole centers are X = 3.5 and 61.5 mm, Y = 3.5 and 52.5 mm. Factory holes are Ø2.75 mm. The user intends to ream them to Ø3.0 mm for M3 fasteners.
- Nominal XC9022 reference: approximately 68 × 56 mm, using a 26-pin header at the left/SD-card end of the Pi GPIO row. Start with the active-area center at X34 Y28 mm and the glass top at Z24.5 mm. These are provisional values for an empty design. Replace them with measurements when available. Use the glass top and active-area datums as inputs to the bezel.

## Build the printable components

1. **Main_Chassis (dark grey)** — Make an open-front octagonal shell with 45° corner chamfers and a flat back for printing. Provide 6 mm standoffs beneath the PCB and a nominal 3 mm back wall. Add slanted horizontal cooling louvers with printable roofs. Provide a recessed Micro-USB plug channel centered at X10.6 mm along the lower wall. Carry the channel out toward the back and leave room for the cable on a flat desk.
2. **Front_Armour_Bezel (dark grey)** — Build an approximately 8 mm thick face-down printable bezel with a recessed, flared hood and an extended flange over the Pi's right-hand connector deck. Make the narrow viewing opening 58.4 × 44.0 mm, concentric with the 57.6 × 43.2 mm active LCD area. Keep the underside of the lip 0.5 mm above the glass. Constrain both the throat and flare to the same center so neither shifts on a parameter change.
3. **Hazard_Stripes_Inlay (safety yellow)** — Create separate angled stripe solids, 1.2 mm thick, flush with the lower bezel chin. Use the same geometry for the stripe solids and the Boolean recesses, with 0.0 mm allowance for MMU3. Keep their shared position and orientation for multipart export.
4. **Ethernet_Uplink_Shroud (matte black)** — Add a bolt-on octagonal collar with four M3 fasteners. Align the chassis and collar openings to the RJ45 jack. Start at Y10.25 mm for a nominal Pi reference. Provide at least an 18 × 16 mm unobstructed rectangular region and room for the cable boot and clip through the full passage. Use a 45° peaked roof where the chassis needs it for printing. The baseline design exposes Ethernet only. A 52 × 20 mm bay is an option when USB access is required.
5. **Angled_Desk_Stand (dark grey)** — Create a separate cradle with a flat desktop face and a 15° seating slope that tilts the display toward the viewer. Provide lower-edge retention and a clearance path for the power cable. Keep a separate flat print orientation and verify the assembled seating position.

## Fasteners and parameters

- Use M3 brass heat-set inserts throughout, 4–5 mm long and approximately Ø4.2 mm OD. Provide four PCB standoff pilots, four front bezel pilots, and four shroud pilots. Each is a blind Ø4.0 × 6.0 mm hole with a 0.5 mm × 45° lead-in. Preserve material beneath each blind hole. Use Ø3.4 mm clearance holes through the printed bezel and shroud, with Ø6.0 × 3.2 mm socket-head counterbores.
- Define named user parameters and drive features with them where practical. Include `pcb_len`, `pcb_wid`, `pcb_corner`, hole pitches and inset, `standoff_height`, `glass_top`, `lcd_active_w`, `lcd_active_h`, `win_w`, `win_h`, `win_offset_x`, `win_offset_y`, `bezel_z_gap`, `bezel_thickness`, `insert_dia`, `insert_depth`, `lead_in`, bolt and counterbore dimensions, `power_x`, `ethernet_y`, `inlay_depth`, and `desk_angle`. Link the screen opening, bezel seat, and nominal screen datum through expressions. Identify any dimensions that remain fixed in sketches.

## Verify and report

- Name the components, bodies, sketches, and features. Group the timeline by printable component and reference assembly. Apply the requested colors and keep reference geometry easy to show or hide.
- Verify the window size and alignment, glass gap, mounting pattern, pilot floors, screw head recesses, cable access, stand seating, and exact inlay fit. Run Fusion interference analysis on the assembled hardware and enclosure with coincident faces excluded. Correct unintended positive-volume overlaps and report the result. Distinguish checks against physical hardware geometry from checks against nominal reference bodies.
- Design for a Prusa MK4S with MMU3. Use flat build faces, overhangs up to 45°, and short bridges. Print the chassis back-down, the bezel and inlays face-down together, the shroud on its mating face, and the stand on its flat base. Verify with PrusaSlicer if available and state whether slicing or physical fit remains unverified.
- Leave the active Fusion model open. Save the Fusion document only if I explicitly request it.
