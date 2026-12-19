// TraceExport.h
// ---------------------------------------------------------------
// Saves a whole run of the simulator as a JSON file, so that the
// TISA-16 Learning Lab (gui/viewer.html) can replay it: step forward,
// step back, see registers, memory, the stack and the pipeline.
//
// The numbers in the file come from the REAL simulator (Simulator::step)
// and the REAL pipeline model (Pipeline::run). The viewer only draws them.
//
// Run it with:   sim --trace run.json program.hex [interrupts.txt]
// ---------------------------------------------------------------

#ifndef TRACEEXPORT_H
#define TRACEEXPORT_H

#include <string>

// Runs the program in hexPath (optionally with an interrupt file) and writes
// the trace to jsonPath. The listing file (same name, ".lst") is added if it exists.
// Returns false and sets "error" if something could not be read or written.
bool exportTrace(const std::string& hexPath, const std::string& interruptPath,
                 const std::string& jsonPath, long limit, std::string& error);

#endif
