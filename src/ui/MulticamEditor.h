#pragma once
#include "core/Document.h"

class QWidget;

void editMulticam(QWidget* parent, Document& document, const Document::MulticamSelection& selection,
                  ProjectSnapshot preview, bool hardwareDecode);
