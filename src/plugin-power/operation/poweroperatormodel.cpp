// SPDX-FileCopyrightText: 2018-2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later
#include "poweroperatormodel.h"

PowerOperatorModel::PowerOperatorModel(QObject *parent)
: QAbstractListModel(parent)
{
    appendRow(new PowerOperator(0, tr("Shut down"), true, true));
    appendRow(new PowerOperator(1, tr("Suspend"), true, true));
    appendRow(new PowerOperator(2, tr("Hibernate"), true, true));
    appendRow(new PowerOperator(3, tr("Turn off the monitor"), true, true));
    appendRow(new PowerOperator(4, tr("Show the shutdown Interface"), true, true));
    appendRow(new PowerOperator(5, tr("Do nothing"), true, true));
}

PowerOperatorModel::~PowerOperatorModel()
{
    qDeleteAll(m_powerOperatorList);
    m_powerOperatorList.resize(0);
}

int PowerOperatorModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    return visibleRowCount();
}

QVariant PowerOperatorModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) 
        return {};
    const auto operatorItem = visibleOperatorAt(index.row());
    if (!operatorItem)
        return {};
    switch (role) {
    case KeyRole:
        return operatorItem->key;
    case TextRole:
        return operatorItem->text;
    case EnableRole:
        return operatorItem->enable;
    case VisibleRole:
        return operatorItem->visible;
    }

    return QVariant();
}

void PowerOperatorModel::appendRow(PowerOperator *powerOperator)
{
    beginInsertRows(QModelIndex(), rowCount(), rowCount());
    m_powerOperatorList.append(powerOperator);
    endInsertRows();
}

void PowerOperatorModel::setEnable(int index, bool enable)
{
    if (index >= 0 && index < m_powerOperatorList.size()) {
        m_powerOperatorList[index]->enable = enable;
        emit dataChanged(PowerOperatorModel::index(index, 0), PowerOperatorModel::index(index, 0));
    }
}

void PowerOperatorModel::setVisible(int index, bool visible)
{
    if (index < 0 || index >= m_powerOperatorList.size())
        return;
    if (m_powerOperatorList[index]->visible == visible)
        return;

    beginResetModel();
    m_powerOperatorList[index]->visible = visible;
    ++m_revision;
    endResetModel();
    Q_EMIT revisionChanged();
}

QHash<int, QByteArray> PowerOperatorModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[KeyRole] = "key";
    roles[TextRole] = "text";
    roles[EnableRole] = "enable";
    roles[VisibleRole] = "visible";
    return roles;
}

quint8 PowerOperatorModel::keyOfIndex(int rowIndex) const
{
    const auto operatorItem = visibleOperatorAt(rowIndex);
    return operatorItem ? operatorItem->key : quint8(-1);
}

int PowerOperatorModel::indexOfKey(quint8 key) const
{
    int rowIndex = 0;
    for (PowerOperator *item : m_powerOperatorList) {
        if (!item->visible)
            continue;
        if (item->key == key)
            return rowIndex;
        ++rowIndex;
    }
    return -1;
}

int PowerOperatorModel::visibleRowCount() const
{
    int count = 0;
    for (PowerOperator *item : m_powerOperatorList) {
        if (item->visible)
            ++count;
    }
    return count;
}

PowerOperator *PowerOperatorModel::visibleOperatorAt(int rowIndex) const
{
    if (rowIndex < 0)
        return nullptr;
    int visibleRow = 0;
    for (PowerOperator *item : m_powerOperatorList) {
        if (!item->visible)
            continue;
        if (visibleRow == rowIndex)
            return item;
        ++visibleRow;
    }
    return nullptr;
}
