//
// Created by ssj5v on 04-12-2026.
//
// MTableDataAsset - a .csv file as a read-only table.
//
//   - The first line is the header: the column names.
//   - Every later line is a row. Rows and columns are 0-based.
//   - The first column is the row's key, for lookups by name:
//
//       Name,   Damage, Weight
//       Sword,  12,     3.5
//       Bow,    8,      1.2
//
//       local items = ...                       -- an MTableDataAsset
//       items:getValueByKey("Sword", "Damage")  -- "12"
//       items:getValue(1, "Weight")             -- "1.2"
//
// Fields follow RFC 4180: a field in double quotes may hold commas, line
// breaks and doubled quotes ("Smith, John" / "6"" tall"). Blank lines are
// skipped; CRLF and LF line endings and a UTF-8 BOM are accepted. Values are
// strings, not trimmed; convert them where they are used.
//
// Editing (the editor's Table Editor; not bound to scripts): the functions
// below change the table in memory and mark the asset dirty; save() writes it
// back as CSV, quoting fields that need it.
//

#ifndef TABLE_DATA_ASSET_H
#define TABLE_DATA_ASSET_H

#include <unordered_map>
#include <vector>

#include "data_asset.h"

SCRIPT_BIND_CLASS()
class MTableDataAsset : public MDataAsset
{
    DEFINE_OBJECT_SUBCLASS(MTableDataAsset)
public:
    explicit MTableDataAsset(const SString& path);

    // -- Shape -------------------------------------------------------------------
    SCRIPT_BIND_FUNC()
    int getRowCount() const { return static_cast<int>(tableData.size()); }
    SCRIPT_BIND_FUNC()
    int getColumnCount() const { return static_cast<int>(colHeaders.size()); }
    SCRIPT_BIND_FUNC()
    std::vector<SString> getAllColumnNames() const { return colHeaders; }
    SCRIPT_BIND_FUNC()
    bool hasColumn(const SString& columnName) const { return columnToIndex.contains(columnName); }
    // -1 if there is no such column.
    SCRIPT_BIND_FUNC()
    int getColumnIndex(const SString& columnName) const;

    // -- By index ----------------------------------------------------------------
    // Empty (with a warning) when the row or column is out of range.
    SCRIPT_BIND_FUNC()
    SString getValueAt(int row, int column) const;
    SCRIPT_BIND_FUNC()
    SString getValue(int row, const SString& columnName) const;
    SCRIPT_BIND_FUNC()
    std::vector<SString> getRow(int row) const;
    SCRIPT_BIND_FUNC()
    std::vector<SString> getAllValuesInColumn(const SString& columnName) const;

    // -- By key (the first column) -----------------------------------------------
    SCRIPT_BIND_FUNC()
    bool hasRow(const SString& key) const { return keyToRow.contains(key); }
    // -1 if no row has this key.
    SCRIPT_BIND_FUNC()
    int findRow(const SString& key) const;
    SCRIPT_BIND_FUNC()
    SString getValueByKey(const SString& key, const SString& columnName) const;

    bool requestReload() override { valid = loadFromSource(); clearDirty(); return valid; }

    // -- Editing -----------------------------------------------------------------
    // Out-of-range indices are ignored (return false). Insert positions are
    // clamped to the end. A new column is filled with empty values; a new row
    // has one empty value per column.
    bool setValueAt(int row, int column, const SString& value);
    bool insertRow(int index);
    bool removeRow(int index);
    bool moveRow(int from, int to);
    bool insertColumn(int index, const SString& columnName);
    bool removeColumn(int index);
    bool renameColumn(int index, const SString& columnName);
    bool moveColumn(int from, int to);
    // Replaces the whole table (undo snapshots). False, and nothing changes,
    // if a row's size doesn't match the column count.
    bool setTable(std::vector<SString> columns, std::vector<std::vector<SString>> rows);

    // Read access for editors (no copies).
    [[nodiscard]] const std::vector<SString>&              getColumnNamesRef() const { return colHeaders; }
    [[nodiscard]] const std::vector<std::vector<SString>>& getRowsRef() const       { return tableData; }

    // Writes the table back to its file as CSV.
    bool save() override;

    // The table as CSV text: header line, then one line per row, CRLF line
    // endings. Fields with a comma, quote, line break or edge spaces are quoted.
    [[nodiscard]] static SString toCSV(const std::vector<SString>& columns,
                                       const std::vector<std::vector<SString>>& rows);

private:
    // Rebuilds columnToIndex / keyToRow after an edit (no warnings).
    void rebuildLookups();
    bool loadFromSource();
    // Fills the table from CSV text. On failure the table is left empty.
    bool parseFromRawCSV(const SString& rawCSV);
    void clear();
    [[nodiscard]] bool isRowInRange(int row) const;

private:
    std::vector<SString>              colHeaders;
    std::vector<std::vector<SString>> tableData;   // every row has colHeaders.size() values

    // Lookups
    std::unordered_map<SString, int> columnToIndex;
    std::unordered_map<SString, int> keyToRow;       // first column -> row
};

#endif //TABLE_DATA_ASSET_H
