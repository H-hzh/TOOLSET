#ifndef COPYSERVICE_H
#define COPYSERVICE_H

#include <QString>
#include <QStringList>

#include "copyplan.h"

class CopyService
{
public:
    static bool buildPlan(const QStringList &rawSources,
                          const QStringList &rawTargets,
                          CopyPlan *plan,
                          QString *errorMessage);
};

#endif // COPYSERVICE_H