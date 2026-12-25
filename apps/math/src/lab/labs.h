/* labs.h - every lab, one file per part of the programme. */
#ifndef MB_LABS_H
#define MB_LABS_H

#include "lab.h"

/* algebra.c */
extern const LabDef LAB_AREA, LAB_SUM;
/* functions.c */
extern const LabDef LAB_MATCH_CURVE, LAB_MATCH_LINE, LAB_RATE, LAB_GROWTH;
/* machines.c */
extern const LabDef LAB_MACHINE, LAB_LOGS;
/* chance.c */
extern const LabDef LAB_FREQUENCIES, LAB_CASES, LAB_BALANCE, LAB_SPREAD, LAB_BELL, LAB_BELL_AREA;
/* vectors.c */
extern const LabDef LAB_COMBINE, LAB_DOT, LAB_PROJECTION, LAB_EIGEN;
/* matrices.c */
extern const LabDef LAB_MATRIX_GRID, LAB_MATRIX_POINT, LAB_COMPOSE, LAB_DETERMINANT, LAB_INVERSE, LAB_LAYER;
/* derivatives.c */
extern const LabDef LAB_SECANT, LAB_TANGENT, LAB_SLOPE_CURVE, LAB_MINIMUM;
/* rules.c */
extern const LabDef LAB_RULES, LAB_CHAIN;
/* gradients.c */
extern const LabDef LAB_GRADIENT_ARROW, LAB_STEEPEST, LAB_PARTIAL, LAB_DIRECTIONAL;
/* jacobian.c */
extern const LabDef LAB_JACOBIAN;
/* descent.c */
extern const LabDef LAB_DESCENT_STEP, LAB_DESCENT_RATE;
/* optimisers.c */
extern const LabDef LAB_FIT_LINE, LAB_BATCH, LAB_MOMENTUM, LAB_ADAM;
/* neurons.c */
extern const LabDef LAB_NEURON, LAB_RELU, LAB_SOFTMAX;
/* training.c */
extern const LabDef LAB_TRAIN, LAB_OVERFIT;
/* graphs.c */
extern const LabDef LAB_GRAPH_FORWARD, LAB_GRAPH_BACKWARD, LAB_GRAPH_MISTAKE;
/* images.c */
extern const LabDef LAB_CONVOLUTION, LAB_WHICH_KERNEL, LAB_POOLING;

#endif
