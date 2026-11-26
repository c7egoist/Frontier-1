// Per-instance note cards. Rich text is a browser draft, stored alongside the legacy plain Notes field.
import React, { useEffect, useRef, useState } from "react";
import "./NotesCards.css";

const Escape = (Text) => String(Text || "").replace(/[&<>"']/g, (Char) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[Char]).replace(/\n/g, "<br>");
const Color = (Value) => /^#[0-9a-f]{6}$/i.test(Value || "") ? Value : "#d6d6d6";
const Size = (Value) => Math.max(8, Math.min(48, Number(Value) || 12));
const Blank = (Id) => ({ Id, Title: "Note", Html: "", Color: "#d6d6d6", Size: 12 });

// Allow only text formatting, not executable markup or arbitrary saved/pasted styles.
export function SafeNotesHtml(Html) {
  if (typeof document === "undefined") return Escape(Html);
  const Template = document.createElement("template");
  Template.innerHTML = String(Html || "");
  const Walk = (Node) => {
    if (Node.nodeType === 3) return Escape(Node.nodeValue);
    if (Node.nodeType !== 1) return "";
    const Tag = Node.tagName.toLowerCase();
    if (["script", "style", "iframe", "object"].includes(Tag)) return "";
    if (Tag === "br") return "<br>";
    const Body = [...Node.childNodes].map(Walk).join("");
    if (Tag === "b" || Tag === "strong") return `<strong>${Body}</strong>`;
    if (Tag === "u") return `<u>${Body}</u>`;
    if (Tag === "div" || Tag === "p") return `<div>${Body || "<br>"}</div>`;
    if (Tag === "span" || Tag === "font") {
      const Rules = [];
      const Ink = Node.style.color || (Tag === "font" ? Node.getAttribute("color") : "");
      if (Ink && /^(#[0-9a-f]{3,8}|rgba?\([\d\s.,%]+\))$/i.test(Ink)) Rules.push(`color:${Ink}`);
      const FontSize = Node.style.fontSize;
      if (/^\d+(?:\.\d+)?px$/.test(FontSize) && parseFloat(FontSize) >= 8 && parseFloat(FontSize) <= 48) Rules.push(`font-size:${FontSize}`);
      if (Node.style.fontWeight === "bold" || Number(Node.style.fontWeight) >= 600) Rules.push("font-weight:bold");
      if (Node.style.textDecoration.includes("underline")) Rules.push("text-decoration:underline");
      return Rules.length ? `<span style="${Rules.join(";")}">${Body}</span>` : Body;
    }
    return Body;
  };
  return [...Template.content.childNodes].map(Walk).join("");
}

function Note({ Card, Index, Update, Remove, LegacyLabel }) {
  const Editor = useRef(null);
  const Selection = useRef(null);
  const PendingSize = useRef(Card.Size || 12);
  const [SettingsOpen, SetSettingsOpen] = useState(false);
  const [CurrentSize, SetCurrentSize] = useState(Size(Card.Size));
  const [CurrentColor, SetCurrentColor] = useState(Color(Card.Color));
  const Html = SafeNotesHtml(Card.Html);
  useEffect(() => {
    if (Editor.current && document.activeElement !== Editor.current && Editor.current.innerHTML !== Html) Editor.current.innerHTML = Html;
  }, [Html]);
  const Remember = () => {
    const Selected = window.getSelection();
    if (Selected?.rangeCount && Editor.current?.contains(Selected.anchorNode) && Editor.current.contains(Selected.focusNode)) Selection.current = Selected.getRangeAt(0).cloneRange();
  };
  const Restore = () => {
    // Do not replace an already focused caret: doing so clears the browser's pending bold/underline typing state.
    if (document.activeElement === Editor.current) return;
    Editor.current?.focus();
    const Selected = window.getSelection();
    if (Selection.current && Editor.current?.contains(Selection.current.commonAncestorContainer)) {
      Selected.removeAllRanges();
      Selected.addRange(Selection.current);
    }
  };
  const NormalizeSizes = () => {
    Editor.current?.querySelectorAll('font[size="7"]').forEach((Node) => { Node.removeAttribute("size"); Node.style.fontSize = `${PendingSize.current}px`; });
  };
  const Save = () => {
    NormalizeSizes();
    const Node = Editor.current;
    Update({ Html: SafeNotesHtml(Node.innerHTML) }, Node.innerText ?? Node.textContent ?? "");
    Remember();
  };
  const Command = (Name, Value = null) => {
    Restore();
    // Use semantic elements and a temporary font size marker so arbitrary px sizes persist.
    document.execCommand("styleWithCSS", false, false);
    document.execCommand(Name, false, Value);
    NormalizeSizes();
    Remember();
    Save();
  };
  const SetColor = (Next) => {
    SetCurrentColor(Next);
    const HasSelection = Selection.current && !Selection.current.collapsed;
    if (HasSelection) Command("foreColor", Next);
    else { Update({ Color: Next }); Restore(); document.execCommand("foreColor", false, Next); Remember(); }
  };
  const SetSize = (Next) => {
    const N = Size(Next); PendingSize.current = N; SetCurrentSize(N);
    const HasSelection = Selection.current && !Selection.current.collapsed;
    if (HasSelection) Command("fontSize", "7");
    else { Update({ Size: N }); Restore(); document.execCommand("fontSize", false, "7"); Remember(); }
  };
  return (
    <article className="note-item" data-note-card>
      <div className="note-item-head">
        <input aria-label={`Note ${Index + 1} header`} className="note-title" value={Card.Title ?? "Note"} placeholder="Note header" onChange={(Event) => Update({ Title: Event.target.value })} />
        <button type="button" className="note-icon-button" aria-label={`Settings for note ${Index + 1}`} title="Text settings" aria-expanded={SettingsOpen} onClick={() => SetSettingsOpen(!SettingsOpen)}>⚙</button>
        <button type="button" className="note-icon-button note-remove" aria-label={`Remove note ${Index + 1}`} title="Remove note" onClick={Remove}>−</button>
      </div>
      {SettingsOpen && <div className="note-settings" role="group" aria-label={`Note ${Index + 1} text settings`}>
        <label>Colour <input type="color" aria-label={`Note ${Index + 1} text colour`} value={CurrentColor} onChange={(Event) => SetColor(Event.target.value)} /></label>
        <label>Size <select aria-label={`Note ${Index + 1} font size`} value={CurrentSize} onChange={(Event) => SetSize(Event.target.value)}>{[8, 10, 11, 12, 14, 16, 18, 20, 24, 28, 32, 36, 40, 48].map((N) => <option key={N} value={N}>{N}</option>)}</select> <span>px</span></label>
        <button type="button" aria-label={`Bold note ${Index + 1}`} title="Bold selection or new text" onMouseDown={(Event) => Event.preventDefault()} onClick={() => Command("bold")}><b>B</b></button>
        <button type="button" aria-label={`Underline note ${Index + 1}`} title="Underline selection or new text" onMouseDown={(Event) => Event.preventDefault()} onClick={() => Command("underline")}><u>U</u></button>
        <small>Select text to format it, or set the style before typing.</small>
      </div>}
      <div ref={Editor} className="note-editor" role="textbox" aria-multiline="true" aria-label={Index === 0 ? LegacyLabel : `Note ${Index + 1} text`} contentEditable suppressContentEditableWarning data-placeholder="Write a note…" style={{ color: Color(Card.Color), fontSize: `${Size(Card.Size)}px` }} onInput={Save} onKeyUp={Remember} onMouseUp={Remember} onFocus={Remember} onPaste={(Event) => { Event.preventDefault(); document.execCommand("insertText", false, Event.clipboardData.getData("text/plain")); Save(); }} onDrop={(Event) => { Event.preventDefault(); Restore(); document.execCommand("insertText", false, Event.dataTransfer.getData("text/plain")); Save(); }} />
    </article>
  );
}

export function NotesEditor({ Values, Change, LegacyKey = "Notes", LegacyLabel = "Instance notes" }) {
  const Key = `${LegacyKey} Cards`;
  const Cards = Array.isArray(Values[Key]) ? Values[Key] : [{ ...Blank("legacy"), Html: Escape(Values[LegacyKey] || "") }];
  const Store = (Next, Plain) => {
    Change(Key, Next);
    if (Plain !== undefined) Change(LegacyKey, Plain);
  };
  const Text = (Html) => {
    const Node = document.createElement("div"); Node.innerHTML = SafeNotesHtml(Html);
    const Read = (Item) => Item.nodeType === 3 ? Item.nodeValue : Item.nodeType !== 1 ? "" : Item.tagName === "BR" ? "\n" : [...Item.childNodes].map(Read).join("") + (Item.tagName === "DIV" ? "\n" : "");
    return [...Node.childNodes].map(Read).join("").replace(/\n$/, "");
  };
  return <div className="note-collection">
    <div className="note-collection-head"><span>{Cards.length} {Cards.length === 1 ? "note" : "notes"}</span><button type="button" className="note-add" aria-label="Add note card" onClick={() => Store([...Cards, Blank(globalThis.crypto?.randomUUID?.() || `note-${Date.now()}-${Math.random()}`)])}>+ <span>Add note</span></button></div>
    {Cards.map((Card, Index) => <Note key={Card.Id} Card={Card} Index={Index} LegacyLabel={LegacyLabel} Update={(Patch, Plain) => Store(Cards.map((Each, At) => At === Index ? { ...Each, ...Patch } : Each), Index === 0 ? Plain : undefined)} Remove={() => { const Next = Cards.filter((_, At) => At !== Index); Store(Next, Index === 0 ? (Next[0] ? Text(Next[0].Html) : "") : undefined); }} />)}
    {Cards.length === 0 && <p className="note-empty">No notes yet. Add a card to get started.</p>}
  </div>;
}
