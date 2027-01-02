#ifndef CONTROLCOMMANDHELP_H
#define CONTROLCOMMANDHELP_H

#include <QStringList>

// The command's help, its usage is shown for the invalid arguments too
struct ControlCommandHelp
{
    // The note of a command with the list action
    static constexpr const char *listNote =
            "list: fields=<key>,... prints only these keys, brief=1 skips the zero and empty ones";

    const char *summary = "";
    QStringList usages; // by the command's actions
    QStringList notes; // about the arguments

    QString usageText() const;
};

#endif // CONTROLCOMMANDHELP_H
