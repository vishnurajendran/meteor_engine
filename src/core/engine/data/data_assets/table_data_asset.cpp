//
// Created by ssj5v on 04-12-2026.
//

#include "table_data_asset.h"

#include <string>

#include "core/engine/assetmanagement/source/asset_sources.h"
#include "core/utils/logger.h"

#include <algorithm>

namespace
{
    constexpr char SEPARATOR = ',';
    constexpr char QUOTE     = '"';

    // RFC 4180 records. A record that is one empty field (a blank line) is
    // dropped. Returns false, with `error` set, on an unclosed quote.
    bool splitCSV(const std::string& text, std::vector<std::vector<SString>>& records, std::string& error)
    {
        records.clear();
        std::vector<SString> record;
        std::string field;
        bool inQuotes   = false;
        bool fieldQuoted = false;

        auto endField = [&]()
        {
            record.emplace_back(field);
            field.clear();
            fieldQuoted = false;
        };
        auto endRecord = [&]()
        {
            endField();
            const bool blank = record.size() == 1 && record[0].empty();
            if (!blank)
                records.push_back(std::move(record));
            record.clear();
        };

        // Skip a UTF-8 BOM (Excel writes one).
        size_t i = text.size() >= 3 && text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
        for (; i < text.size(); ++i)
        {
            const char c = text[i];
            if (inQuotes)
            {
                if (c == QUOTE)
                {
                    if (i + 1 < text.size() && text[i + 1] == QUOTE)
                    {
                        field += QUOTE;   // "" inside quotes is a literal quote
                        ++i;
                    }
                    else
                        inQuotes = false;
                }
                else
                    field += c;
                continue;
            }

            if (c == QUOTE && field.empty() && !fieldQuoted)
            {
                inQuotes    = true;
                fieldQuoted = true;
            }
            else if (c == SEPARATOR)
                endField();
            else if (c == '\r' || c == '\n')
            {
                if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
                    ++i;
                endRecord();
            }
            else
                field += c;   // includes a stray quote mid-field, kept as written
        }

        if (inQuotes)
        {
            error = "a quoted field is never closed";
            records.clear();
            return false;
        }
        if (!field.empty() || fieldQuoted || !record.empty())
            endRecord();   // no newline at the end of the file
        return true;
    }
}

MTableDataAsset::MTableDataAsset(const SString& path) : MDataAsset(path)
{
    name  = "TableDataAsset";
    valid = loadFromSource();
}

// -- Lookups --------------------------------------------------------------------------

bool MTableDataAsset::isRowInRange(int row) const
{
    if (row >= 0 && row < getRowCount())
        return true;
    MWARN(SString::format("MTableDataAsset: row {0} is out of range (0-{1}) in {2}",
                          SString::fromInt(row), SString::fromInt(getRowCount() - 1), path));
    return false;
}

int MTableDataAsset::getColumnIndex(const SString& columnName) const
{
    const auto it = columnToIndex.find(columnName);
    return it != columnToIndex.end() ? it->second : -1;
}

SString MTableDataAsset::getValueAt(int row, int column) const
{
    if (!isRowInRange(row))
        return {};
    if (column < 0 || column >= getColumnCount())
    {
        MWARN(SString::format("MTableDataAsset: column {0} is out of range (0-{1}) in {2}",
                              SString::fromInt(column), SString::fromInt(getColumnCount() - 1), path));
        return {};
    }
    return tableData[row][column];
}

SString MTableDataAsset::getValue(int row, const SString& columnName) const
{
    const int column = getColumnIndex(columnName);
    if (column < 0)
    {
        MWARN("MTableDataAsset: no column '" + columnName + "' in " + path);
        return {};
    }
    return getValueAt(row, column);
}

std::vector<SString> MTableDataAsset::getRow(int row) const
{
    if (!isRowInRange(row))
        return {};
    return tableData[row];
}

std::vector<SString> MTableDataAsset::getAllValuesInColumn(const SString& columnName) const
{
    const int column = getColumnIndex(columnName);
    if (column < 0)
    {
        MWARN("MTableDataAsset: no column '" + columnName + "' in " + path);
        return {};
    }

    std::vector<SString> columnValues;
    columnValues.reserve(tableData.size());
    for (const auto& row : tableData)
        columnValues.push_back(row[column]);
    return columnValues;
}

int MTableDataAsset::findRow(const SString& key) const
{
    const auto it = keyToRow.find(key);
    return it != keyToRow.end() ? it->second : -1;
}

SString MTableDataAsset::getValueByKey(const SString& key, const SString& columnName) const
{
    const int row = findRow(key);
    if (row < 0)
    {
        MWARN("MTableDataAsset: no row '" + key + "' in " + path);
        return {};
    }
    return getValue(row, columnName);
}

// -- Loading --------------------------------------------------------------------------

void MTableDataAsset::clear()
{
    colHeaders.clear();
    tableData.clear();
    columnToIndex.clear();
    keyToRow.clear();
}

bool MTableDataAsset::loadFromSource()
{
    clear();
    SString raw;
    if (!MAssetSources::getActive()->readText(path, raw))
    {
        MERROR("MTableDataAsset: could not read " + path);
        return false;
    }
    return parseFromRawCSV(raw);
}

bool MTableDataAsset::parseFromRawCSV(const SString& rawCSV)
{
    clear();

    std::vector<std::vector<SString>> records;
    std::string error;
    if (!splitCSV(rawCSV.str(), records, error))
    {
        MERROR("MTableDataAsset: " + path + ": " + SString(error));
        return false;
    }

    // An empty file is an empty table, not an error.
    if (records.empty())
        return true;

    // Header
    colHeaders = std::move(records[0]);
    for (int col = 0; col < getColumnCount(); ++col)
    {
        if (colHeaders[col].empty())
            MWARN(SString::format("MTableDataAsset: column {0} has no name in {1}", SString::fromInt(col), path));
        else if (!columnToIndex.try_emplace(colHeaders[col], col).second)
            MWARN("MTableDataAsset: column '" + colHeaders[col] + "' appears more than once in " + path
                  + " - lookups by name use the first");
    }

    // Rows
    tableData.reserve(records.size() - 1);
    for (size_t i = 1; i < records.size(); ++i)
    {
        if (records[i].size() != colHeaders.size())
        {
            // Data lines are 1-based in the file, after the header.
            MERROR(SString::format("MTableDataAsset: row {0} of {1} has {2} values, the header has {3} columns",
                                   SString::fromInt(static_cast<int>(i)), path,
                                   SString::fromInt(static_cast<int>(records[i].size())),
                                   SString::fromInt(getColumnCount())));
            clear();
            return false;
        }

        const int row = static_cast<int>(tableData.size());
        const SString& key = records[i][0];
        if (!key.empty() && !keyToRow.try_emplace(key, row).second)
            MWARN("MTableDataAsset: row key '" + key + "' appears more than once in " + path
                  + " - lookups by key use the first");

        tableData.push_back(std::move(records[i]));
    }
    return true;
}

// -- Editing --------------------------------------------------------------------------

void MTableDataAsset::rebuildLookups()
{
    columnToIndex.clear();
    keyToRow.clear();
    for (int col = 0; col < getColumnCount(); ++col)
        if (!colHeaders[col].empty())
            columnToIndex.try_emplace(colHeaders[col], col);
    if (colHeaders.empty())
        return;
    for (int row = 0; row < getRowCount(); ++row)
        if (!tableData[row][0].empty())
            keyToRow.try_emplace(tableData[row][0], row);
}

bool MTableDataAsset::setValueAt(int row, int column, const SString& value)
{
    if (row < 0 || row >= getRowCount() || column < 0 || column >= getColumnCount())
        return false;
    if (tableData[row][column] == value)
        return true;
    tableData[row][column] = value;
    if (column == 0)
        rebuildLookups();   // the row's key changed
    markDirty();
    return true;
}

bool MTableDataAsset::insertRow(int index)
{
    if (colHeaders.empty())
        return false;   // a row needs at least one column
    index = std::clamp(index, 0, getRowCount());
    tableData.insert(tableData.begin() + index, std::vector<SString>(colHeaders.size()));
    rebuildLookups();
    markDirty();
    return true;
}

bool MTableDataAsset::removeRow(int index)
{
    if (index < 0 || index >= getRowCount())
        return false;
    tableData.erase(tableData.begin() + index);
    rebuildLookups();
    markDirty();
    return true;
}

bool MTableDataAsset::moveRow(int from, int to)
{
    if (from < 0 || from >= getRowCount() || to < 0 || to >= getRowCount())
        return false;
    if (from == to)
        return true;
    auto row = std::move(tableData[from]);
    tableData.erase(tableData.begin() + from);
    tableData.insert(tableData.begin() + to, std::move(row));
    rebuildLookups();
    markDirty();
    return true;
}

bool MTableDataAsset::insertColumn(int index, const SString& columnName)
{
    index = std::clamp(index, 0, getColumnCount());
    colHeaders.insert(colHeaders.begin() + index, columnName);
    for (auto& row : tableData)
        row.insert(row.begin() + index, SString());
    rebuildLookups();
    markDirty();
    return true;
}

bool MTableDataAsset::removeColumn(int index)
{
    if (index < 0 || index >= getColumnCount())
        return false;
    colHeaders.erase(colHeaders.begin() + index);
    for (auto& row : tableData)
        row.erase(row.begin() + index);
    // No columns left: rows would have no values.
    if (colHeaders.empty())
        tableData.clear();
    rebuildLookups();
    markDirty();
    return true;
}

bool MTableDataAsset::renameColumn(int index, const SString& columnName)
{
    if (index < 0 || index >= getColumnCount())
        return false;
    if (colHeaders[index] == columnName)
        return true;
    colHeaders[index] = columnName;
    rebuildLookups();
    markDirty();
    return true;
}

bool MTableDataAsset::moveColumn(int from, int to)
{
    if (from < 0 || from >= getColumnCount() || to < 0 || to >= getColumnCount())
        return false;
    if (from == to)
        return true;
    auto moveIn = [from, to](std::vector<SString>& values)
    {
        SString value = std::move(values[from]);
        values.erase(values.begin() + from);
        values.insert(values.begin() + to, std::move(value));
    };
    moveIn(colHeaders);
    for (auto& row : tableData)
        moveIn(row);
    rebuildLookups();
    markDirty();
    return true;
}

bool MTableDataAsset::setTable(std::vector<SString> columns, std::vector<std::vector<SString>> rows)
{
    for (const auto& row : rows)
        if (row.size() != columns.size())
            return false;
    if (columns.empty())
        rows.clear();
    colHeaders = std::move(columns);
    tableData  = std::move(rows);
    rebuildLookups();
    markDirty();
    return true;
}

// -- Saving ---------------------------------------------------------------------------

namespace
{
    void appendField(std::string& out, const SString& value)
    {
        const std::string& v = value.str();
        const bool quote = v.find_first_of(",\"\r\n") != std::string::npos
                        || (!v.empty() && (v.front() == ' ' || v.back() == ' ' || v.front() == '\t' || v.back() == '\t'));
        if (!quote)
        {
            out += v;
            return;
        }
        out += '"';
        for (const char c : v)
        {
            if (c == '"')
                out += '"';   // a quote inside quotes is doubled
            out += c;
        }
        out += '"';
    }

    void appendLine(std::string& out, const std::vector<SString>& values)
    {
        for (size_t i = 0; i < values.size(); ++i)
        {
            if (i > 0)
                out += ',';
            appendField(out, values[i]);
        }
        // A single empty value would read back as a blank line (skipped).
        if (values.size() == 1 && values[0].empty())
            out += "\"\"";
        out += "\r\n";
    }
}

SString MTableDataAsset::toCSV(const std::vector<SString>& columns, const std::vector<std::vector<SString>>& rows)
{
    std::string out;
    if (columns.empty())
        return out;
    appendLine(out, columns);
    for (const auto& row : rows)
        appendLine(out, row);
    return out;
}

bool MTableDataAsset::save()
{
    auto target = MAssetSources::getWritable();
    if (!target)
    {
        MERROR("MTableDataAsset::save - the asset source is read-only: " + path);
        return false;
    }
    if (!target->writeText(path, toCSV(colHeaders, tableData)))
    {
        MERROR("MTableDataAsset::save - could not write " + path);
        return false;
    }
    clearDirty();
    MLOG("MTableDataAsset::save - saved " + path);
    return true;
}
