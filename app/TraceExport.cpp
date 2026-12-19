// TraceExport.cpp
// Implementation of the trace export (see TraceExport.h).

#include "TraceExport.h"

#include <fstream>
#include <sstream>
#include "Simulator.h"
#include "Pipeline.h"
#include "Isa.h"
#include "Format.h"
#include "../ds/DynamicArray.h"

// A string as JSON text: quotes, backslashes and control characters are escaped.
static std::string jsonString(const std::string& text) {
    std::string result = "\"";
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c == '"') result += "\\\"";
        else if (c == '\\') result += "\\\\";
        else if (c == '\n') result += "\\n";
        else if (c == '\t') result += " ";
        else if ((unsigned char)c < 32) result += " ";
        else result += c;
    }
    return result + "\"";
}

// The pipeline log has one line per cycle:
//   cycle 5:  IF 04 ADD R4, R1, R2 |  ID 03 OUT R1 (stall) |  EX -- | ...
// We turn it into  {"c":5,"s":["04 ADD R4, R1, R2","03 OUT R1","","",""],"stall":0}
static std::string pipelineRowsJson(const std::string& log) {
    std::istringstream lines(log);
    std::string line;
    std::string result = "[";
    bool first = true;
    while (std::getline(lines, line)) {
        if (line.compare(0, 6, "cycle ") != 0) {
            continue;
        }
        size_t colon = line.find(':');
        std::string cycleText = line.substr(6, colon - 6);
        std::string rest = line.substr(colon + 1);
        std::string cells = "";
        bool stall = false;
        size_t start = 0;
        for (int stage = 0; stage < 5; stage++) {
            size_t bar = rest.find('|', start);
            std::string part = rest.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
            start = (bar == std::string::npos) ? rest.size() : bar + 1;
            part = trim(part);
            size_t space = part.find(' ');               // drop the stage name "IF", "ID" ...
            part = (space == std::string::npos) ? "" : trim(part.substr(space + 1));
            if (part == "--") part = "";
            size_t mark = part.find(" (stall)");
            if (mark != std::string::npos) {
                stall = true;
                part = part.substr(0, mark);
            }
            if (stage > 0) cells += ",";
            cells += jsonString(part);
        }
        if (!first) result += ",";
        first = false;
        result += "{\"c\":" + cycleText + ",\"s\":[" + cells + "],\"stall\":" + (stall ? "1" : "0") + "}";
    }
    return result + "]";
}

static std::string statsJson(const PipelineStats& s, const std::string& rows) {
    std::ostringstream out;
    out << "{\"instructions\":" << s.instructions << ",\"cycles\":" << s.cycles
        << ",\"dataHazards\":" << s.hazardInstructions << ",\"stallCycles\":" << s.stallCycles
        << ",\"controlFlushes\":" << s.controlFlushes << ",\"rows\":" << rows << "}";
    return out.str();
}

bool exportTrace(const std::string& hexPath, const std::string& interruptPath,
                 const std::string& jsonPath, long limit, std::string& error) {
    std::ostringstream simOutput;
    Simulator sim(simOutput);
    std::string text;
    if (!readFileToString(hexPath, text)) {
        error = "cannot open '" + hexPath + "'";
        return false;
    }
    if (!sim.loadHexText(text, error)) {
        return false;
    }
    std::string interruptText;
    if (!interruptPath.empty()) {
        if (!readFileToString(interruptPath, interruptText)) {
            error = "cannot open '" + interruptPath + "'";
            return false;
        }
        if (!sim.loadInterruptText(interruptText, error)) {
            return false;
        }
    }
    sim.setInstructionLimit(limit);
    DynamicArray<TraceEntry> trace;
    sim.setTrace(&trace);

    std::ostringstream json;
    json << "{\n\"program\":" << jsonString(hexPath) << ",\n";

    // the listing, if the assembler wrote one next to the hex file
    std::string listing;
    std::string listPath = hexPath;
    if (listPath.size() > 4 && listPath.substr(listPath.size() - 4) == ".hex") {
        listPath = listPath.substr(0, listPath.size() - 4) + ".lst";
    }
    json << "\"listing\":[";
    if (readFileToString(listPath, listing)) {
        std::istringstream lines(listing);
        std::string line;
        bool first = true;
        while (std::getline(lines, line)) {
            if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
            if (!first) json << ",";
            first = false;
            json << jsonString(line);
        }
    }
    json << "],\n";

    json << "\"interrupts\":" << jsonString(interruptText) << ",\n";

    // the memory before the first instruction
    int before[MEMORY_SIZE];
    json << "\"memory0\":[";
    for (int a = 0; a < MEMORY_SIZE; a++) {
        before[a] = sim.getMemoryWord(a);
        json << (a ? "," : "") << before[a];
    }
    json << "],\n";
    json << "\"init\":{\"pc\":" << sim.getPc() << ",\"sp\":" << sim.getSp() << "},\n";

    // one record per step: the state AFTER the instruction ran
    json << "\"steps\":[\n";
    const long MAX_STEPS = 5000;
    long steps = 0;
    bool firstStep = true;
    while (!sim.isFinished() && steps < MAX_STEPS) {
        long countBefore = sim.getInstructionCount();
        simOutput.str("");
        sim.step();
        bool executed = sim.getInstructionCount() > countBefore;
        if (!executed && !sim.isFinished()) {
            continue;
        }
        steps++;
        if (!firstStep) json << ",\n";
        firstStep = false;
        int address = sim.getLastAddress();
        int word = (executed || sim.getState() == STATE_HALTED) && trace.size() > 0 ? trace[trace.size() - 1].word : 0;
        json << "{\"at\":" << address << ",\"word\":" << word
             << ",\"asm\":" << jsonString(executed ? disassemble(word) : "") << ",\"regs\":[";
        for (int r = 0; r < REGISTER_COUNT; r++) {
            json << (r ? "," : "") << sim.getRegister(r);
        }
        json << "],\"pc\":" << sim.getPc() << ",\"sp\":" << sim.getSp()
             << ",\"z\":" << sim.getZFlag() << ",\"n\":" << sim.getNFlag()
             << ",\"ie\":" << sim.getInterruptEnable() << ",\"w\":[";
        bool firstWrite = true;
        for (int a = 0; a < MEMORY_SIZE; a++) {
            int now = sim.getMemoryWord(a);
            if (now != before[a]) {
                json << (firstWrite ? "" : ",") << "[" << a << "," << now << "]";
                firstWrite = false;
                before[a] = now;
            }
        }
        json << "],\"state\":" << sim.getState() << ",\"text\":" << jsonString(simOutput.str()) << "}";
    }
    json << "\n],\n";
    json << "\"final\":{\"state\":" << sim.getState() << ",\"flushes\":" << sim.getPrefetchFlushes()
         << ",\"cut\":" << ((!sim.isFinished()) ? 1 : 0) << "},\n";

    // the pipeline model, once without and once with forwarding
    for (int pass = 0; pass < 2; pass++) {
        Pipeline pipeline(pass == 1);
        std::ostringstream log;
        PipelineStats stats = pipeline.run(trace, log, 100000);
        json << (pass == 0 ? "\"pipeline\":{\"noForwarding\":" : ",\"forwarding\":")
             << statsJson(stats, pipelineRowsJson(log.str()));
    }
    json << "}\n}\n";

    std::ofstream file(jsonPath.c_str());
    if (!file) {
        error = "cannot write '" + jsonPath + "'";
        return false;
    }
    file << json.str();
    return true;
}
