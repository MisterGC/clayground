// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The sizes of the hall and what stands in it, in centimetres: x to the right,
// y up from the floor, z towards the entrance.

.pragma library

var hall = { width: 2600, depth: 1800, height: 620 }
var columns = { across: 4, along: 3, apart: 600, radius: 22 }
var gallery = { height: 300, depth: 500 }           // along the back wall
var stairs = { width: 190, rise: 15, tread: 28 }    // up to it, along the right wall

// floor is what an exhibit stands on: 0, or the gallery
var exhibits = [
    { name: "Globe", shape: "#Sphere", at: [-600, 350], floor: 0, size: [180, 180, 180], color: "#4f86c6" },
    { name: "Blue cube", shape: "#Cube", at: [0, 350], floor: 0, size: [150, 150, 150], color: "#3a5fa8" },
    { name: "Tall cone", shape: "#Cone", at: [600, 350], floor: 0, size: [140, 320, 140], color: "#d9823b" },
    { name: "Long block", shape: "#Cube", at: [0, -650], floor: 0, size: [300, 90, 80], color: "#6d9f71" },
    { name: "Small moon", shape: "#Sphere", at: [600, -650], floor: 300, size: [90, 90, 90], color: "#c9c2a8" },
    { name: "Red post", shape: "#Cylinder", at: [-600, -650], floor: 300, size: [70, 200, 70], color: "#b8473d" }
]
