#ifndef CONTROLFIXUTIL_H
#define CONTROLFIXUTIL_H

#include <QVariant>

struct FilterSimConn;

// How to let the simulated blocked connection through: the commands for the connection's Program
// only, a hint for what the user decides
class ControlFixUtil
{
public:
    static constexpr char helpNote[] =
            "hint and fix (--json only): what blocks it, and the commands to allow it: run all the "
            "commands of one scope, address or program";

    // The "hint" and, in the JSON only, the "fix": [{scope, commands[]}], the narrowest first.
    // The commands of one scope are run all, in their order
    static QVariantMap fixFields(const FilterSimConn &simConn, bool isJson);
};

#endif // CONTROLFIXUTIL_H
