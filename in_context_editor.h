// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QVector3D>

namespace laserapp {

struct SvgDocument;
struct SvgShape;
struct AssemblyComponent;

// ═══════════════════════════════════════════════════════════════
//  In-Context Editor — edit a part while viewing its assembly
//    (Onshape in-context editing parity)
// ═══════════════════════════════════════════════════════════════

/// What type of object is being edited in context.
enum class InContextTarget {
    Part2d,        ///< Editing an SvgDocument part in a 2D assembly
    Part3d,        ///< Editing a 3D component in an assembly
    SubAssembly    ///< Editing a sub-assembly (nested)
};

/// How surrounding (non-edited) parts are displayed.
enum class ContextDisplayMode {
    Normal,        ///< Full color (like Onshape default)
    Transparent,   ///< Semi-transparent overlay at 30% opacity
    Wireframe,     ///< Edges only, no fills
    Hidden,        ///< Not displayed
    Dimmed         ///< Desaturated + reduced opacity
};

/// A reference geometry element from the assembly context
/// that the edited part can snap/constrain to.
struct ContextReference {
    int       sourceComponentId = -1;
    QString   referenceId;      ///< ID within the source component
    QString   label;
    enum Type { Point, Edge, Face, Axis, Plane } type = Point;
    QVector3D position;         ///< World-space position
    QVector3D normal;           ///< Normal (for Face/Plane) or direction (Axis/Edge)
    bool      locked = false;   ///< If true, reference won't move when assembly updates
};

/// Tracks one external reference used by the edited part.
struct ExternalReference {
    int       id = -1;
    int       sourceComponentId = -1;
    QString   sourceGeometryId;
    QString   description;      ///< Human-readable label
    QVector3D cachedPosition;
    QVector3D cachedNormal;
    bool      broken = false;   ///< Source was deleted/moved beyond tolerance

    QJsonObject toJson() const;
    static ExternalReference fromJson(const QJsonObject &obj);
};

/// Notification when the assembly context changes.
struct ContextChangeEvent {
    enum Kind {
        ComponentMoved,
        ComponentDeleted,
        ComponentModified,
        MateChanged,
        ReferenceInvalidated
    };
    Kind    kind;
    int     componentId = -1;
    QString detail;
};

/// Session state for one in-context editing session.
struct InContextSession {
    int                assemblyId = -1;      ///< ID of the parent assembly document
    int                editedComponentId = -1;
    InContextTarget    targetType = InContextTarget::Part2d;
    ContextDisplayMode contextDisplay = ContextDisplayMode::Transparent;

    /// Components that are visible as context (not being edited).
    QVector<int>       visibleContextIds;

    /// External references pulled from the assembly into the edit session.
    QVector<ExternalReference> externalRefs;

    /// Original transform of the edited component (for undo on cancel).
    QVector3D          originalPosition;
    QVector3D          originalRotation;

    bool               modified = false;
    bool               active   = false;

    QJsonObject toJson() const;
    static InContextSession fromJson(const QJsonObject &obj);
};

/// The in-context editing engine.
class InContextEditor : public QObject {
    Q_OBJECT
public:
    explicit InContextEditor(QObject *parent = nullptr);
    ~InContextEditor() override;

    // ── Session lifecycle ─────────────────────────────────────
    /// Begin editing a component inside its assembly context.
    bool beginSession(int assemblyId, int componentId,
                      InContextTarget target = InContextTarget::Part2d);

    /// Commit changes and close the session.
    bool commitSession();

    /// Discard changes and restore original state.
    bool cancelSession();

    /// Is a session currently active?
    bool isActive() const;

    /// Get the current session (read-only).
    const InContextSession &session() const;

    // ── Context display ───────────────────────────────────────
    void setContextDisplayMode(ContextDisplayMode mode);
    ContextDisplayMode contextDisplayMode() const;

    /// Show/hide a specific assembly component in the context view.
    void setComponentVisible(int componentId, bool visible);
    bool isComponentVisible(int componentId) const;

    /// Show all / hide all context components.
    void showAllContext();
    void hideAllContext();

    // ── External references ───────────────────────────────────
    /// Add a reference from the assembly context to the current edit.
    int addExternalReference(int sourceComponentId,
                             const QString &sourceGeometryId,
                             const QVector3D &position,
                             const QVector3D &normal = {},
                             const QString &description = {});

    /// Remove an external reference.
    bool removeExternalReference(int refId);

    /// Get all external references.
    QVector<ExternalReference> externalReferences() const;

    /// Update cached positions of all external references
    /// (called when assembly is re-solved).
    void refreshExternalReferences(
        const QVector<ContextReference> &assemblyRefs);

    /// Check for broken references.
    QVector<ExternalReference> brokenReferences() const;

    // ── Context queries ───────────────────────────────────────
    /// Get available snap/reference points from visible context.
    QVector<ContextReference> availableReferences() const;

    /// Set available references from the assembly solver.
    void setAvailableReferences(const QVector<ContextReference> &refs);

    // ── Notifications ─────────────────────────────────────────
    /// Notify the editor that the assembly context changed.
    void onContextChanged(const ContextChangeEvent &event);

    // ── Persistence ───────────────────────────────────────────
    QJsonObject toJson() const;
    static InContextEditor *fromJson(const QJsonObject &obj,
                                      QObject *parent = nullptr);

signals:
    void sessionStarted(int assemblyId, int componentId);
    void sessionCommitted();
    void sessionCancelled();
    void contextDisplayChanged(int mode);
    void externalReferenceAdded(int refId);
    void externalReferenceRemoved(int refId);
    void externalReferenceBroken(int refId);
    void contextChanged(int componentId, int kind);

private:
    int nextRefId();

    InContextSession session_;
    QVector<ContextReference> availableRefs_;
    int nextRefId_ = 1;
};

} // namespace laserapp
