#pragma once

namespace ai
{
    class LogAnalysis
    {
    public:
        //Constructors
        LogAnalysis() {};

#ifdef GenerateBotTests
        static void RunAnalysis();

        static void AnalysePid();
        static void AnalyseEvents();
        static void AnalyseQuests();
        static void AnalyseCounts();
        static void AnalyseTestResults();
#else
        static void RunAnalysis() {}

        static void AnalysePid() {}
        static void AnalyseEvents() {}
        static void AnalyseQuests() {}
        static void AnalyseCounts() {}
        static void AnalyseTestResults() {}
#endif
    };
}