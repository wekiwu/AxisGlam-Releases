#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Final cleanup for layer properties toolbar removal"""

def cleanup():
    with open('d:/Github/LaserApp/main.cpp', 'r', encoding='utf-8') as f:
        content = f.read()
    
    # Remove the "Also update toolbar for consistency" line and the if statement
    content = content.replace(
        '\t\t\t\t// Also update toolbar for consistency\n\t\t\t\tif (layerPropsToolbarName_) layerPropsToolbarName_->setText(nameEdit->text());\n',
        ''
    )
    
    # Rename syncLayerToolbarFromDoc to syncLayerCompartmentFromDoc
    content = content.replace('syncLayerToolbarFromDoc()', 'syncLayerCompartmentFromDoc()')
    content = content.replace('void syncLayerToolbarFromDoc() {', 'void syncLayer CompartmentFromDoc() {')
    
    # Replace the entire syncLayerToolbarFromDoc function with compartment-only version
    # Find the function and replace it
    func_start = content.find('\tvoid syncLayerToolbarFromDoc() {')
    if func_start != -1:
        # Find the end of the function (next function  definition)
        func_end = content.find('\n\tvoid syncImageToolbarFromDoc() {', func_start)
        if func_end != -1:
            # Extract just the compartment syncing part
            new_func = '\tvoid syncLayerCompartmentFromDoc() {\n'
            new_func += '\t\tif (!layerToolbarCompartment_) return;\n'
            new_func += '\t\tsyncingLayerBasicUi_ = true;\n'
            new_func += '\t\tif (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty() || \n'
            new_func += '\t\t\tactiveLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) {\n'
            new_func += '\t\t\tsyncingLayerBasicUi_ = false;\n'
            new_func += '\t\t\treturn;\n'
            new_func += '\t\t}\n'
            new_func += '\t\tconst auto &layer = structuredDoc_->layers[activeLayerIndex_];\n'
            new_func += '\t\tconst bool modeEnabled = (layer.opType == laserapp::LayerOperationType::Engrave);\n'
            new_func += '\t\tlayerToolbarCompartment_->nameEdit()->setText(layer.name);\n'
            new_func += '\t\tlayerToolbarCompartment_->typeCombo()->setCurrentIndex(opTypeToIndex(layer.opType));\n'
            new_func += '\t\tlayerToolbarCompartment_->modeCombo()->setCurrentIndex(engraveModeToIndex(layer.engraveMode));\n'
            new_func += '\t\tlayerToolbarCompartment_->modeCombo()->setEnabled(modeEnabled);\n'
            new_func += '\t\tlayerToolbarCompartment_->speedSpin()->setValue(std::max(0.0, layer.feedRateMmPerMin) / 60.0);\n'
            new_func += '\t\tlayerToolbarCompartment_->powerSpin()->setValue(std::clamp(double(layer.powerS) / 10.0, 0.0, 100.0));\n'
            new_func += '\t\tlayerToolbarCompartment_->passesSpin()->setValue(layer.passes);\n'
            new_func += '\t\tlayerToolbarCompartment_->wobbleCheck()->setChecked(layer.wobbleEnabled);\n'
            new_func += '\t\tconst int cwi = layerToolbarCompartment_->wobblePatternCombo()->findData(layer.wobblePattern);\n'
            new_func += '\t\tlayerToolbarCompartment_->wobblePatternCombo()->setCurrentIndex(cwi >= 0 ? cwi : 0);\n'
            new_func += '\t\tlayerToolbarCompartment_->wobblePatternCombo()->setEnabled(layer.wobbleEnabled);\n'
            new_func += '\t\tconst int cfi = layerToolbarCompartment_->fillStrategyCombo()->findData(layer.fillStrategy);\n'
            new_func += '\t\tlayerToolbarCompartment_->fillStrategyCombo()->setCurrentIndex(cfi >= 0 ? cfi : 0);\n'
            new_func += '\t\tconst int cpi = layerToolbarCompartment_->penboxCombo()->findData(layer.penboxName);\n'
            new_func += '\t\tlayerToolbarCompartment_->penboxCombo()->setCurrentIndex(cpi >= 0 ? cpi : 0);\n'
            new_func += '\t\tlayerToolbarCompartment_->visibleCheck()->setChecked(layer.visible);\n'
            new_func += '\t\tlayerToolbarCompartment_->lockedCheck()->setChecked(layer.locked);\n'
            new_func += '\t\tsyncingLayerBasicUi_ = false;\n'
            new_func += '\t}\n\n'
            
            content = content[:func_start] + new_func + content[func_end:]
    
    with open('d:/Github/LaserApp/main.cpp', 'w', encoding='utf-8', newline='\n') as f:
        f.write(content)
    
    print("Cleanup complete!")

if __name__ == '__main__':
    cleanup()
