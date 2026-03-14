// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>

/**
 * @brief Import a material preset from EasySet cloud service into the local library.
 * 
 * This function fetches, decrypts, parses, and imports material parameters from
 * the EasySet cloud platform. It handles the full import workflow including:
 * - Fetching encrypted data from EasySet API
 * - Decrypting the response
 * - Parsing material parameters
 * - Converting to local material library format
 * - Handling duplicates and naming conflicts
 * 
 * @param parent Parent widget for error dialogs
 * @param materialParaId EasySet material parameter ID to import
 * @return Number of materials successfully imported (typically 1, or 0 on failure)
 */
int easySetTryImportMaterialParaIntoLibrary(QWidget *parent, int materialParaId);
