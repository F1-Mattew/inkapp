/* labs.h - every lab, one file per part of the programme. */
#ifndef MB_LABS_H
#define MB_LABS_H

#include "lab.h"

/* functions.c */
extern const LabDef LAB_MATCH_CURVE;
/* matrices.c */
extern const LabDef LAB_MATRIX_GRID, LAB_MATRIX_POINT;
/* gradients.c */
extern const LabDef LAB_GRADIENT_ARROW, LAB_STEEPEST;
/* descent.c */
extern const LabDef LAB_DESCENT_STEP, LAB_DESCENT_RATE;
/* graphs.c */
extern const LabDef LAB_GRAPH_FORWARD, LAB_GRAPH_BACKWARD, LAB_GRAPH_MISTAKE;
/* images.c */
extern const LabDef LAB_CONVOLUTION, LAB_WHICH_KERNEL, LAB_POOLING;

#endif
