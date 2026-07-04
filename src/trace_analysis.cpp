/*
 * Created on: 2025-08-05.
 *
 * This file defines the main function to conduct trace analysis.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#include "global/cli.h"
#include "trace_analyzer/analyzer_factory.h"
#include "trace_loader/loader_factory.h"
#include "utils/logger.h"

int main(int argc, char **argv)
{
    // Parse CLI parameters (also load the profile JSON file)
    reef::CLI::parseParameters(argc, argv);

    // (1) Prepare trace analyzer

    reef::Logger::dumpInfoMsg("Prepare trace analyzer...");

    reef::AnalyzerPtrVariant analyzer_ptr_variant;
    reef::AnalyzerFactory::initTraceAnalyzer(analyzer_ptr_variant);
    reef::AnalyzerFactory::getTraceAnalyzer(analyzer_ptr_variant);

    // (2) Prepare workloads

    // Load trace files
    reef::LoaderPtrVariant loader_ptr_variant;
    reef::LoaderFactory::initTraceLoader(loader_ptr_variant);
    reef::LoaderFactory::getTraceLoader(loader_ptr_variant, true);

    // (3) Conduct trace analysis

    reef::Logger::dumpInfoMsg("Conduct trace analysis...");

    std::visit([&loader_ptr_variant](auto&& analyzer_ptr) { analyzer_ptr->analyze(loader_ptr_variant); }, analyzer_ptr_variant);

    // (4) Dump analyzed results

    reef::Logger::dumpInfoMsg("Dump analyzed results...");

    std::visit([](auto&& analyzer_ptr) { analyzer_ptr->dump(); }, analyzer_ptr_variant);

    return 0;
}
