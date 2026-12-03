/*============================================================================================================================================
                                                 HMIDOM.JS
============================================================================================================================================*/
// 🧩 Tiny DOM construction helpers shared by every HMI app (no framework): element builder, icon markup,
//    node clearing and a numeric readout formatter.

export function el(tag, attributes = {}, ...children)
{
    const node = document.createElement(tag);
    for (const [key, value] of Object.entries(attributes ?? {}))
    {
        if (value === null || value === undefined || value === false) continue;
        if (key === "class" || key === "className") node.className = value;
        else if (key === "html") node.innerHTML = value;
        else if (key === "text") node.textContent = value;
        else if (key === "style" && typeof value === "object")
        {
            for (const [prop, v] of Object.entries(value))
            {
                if (prop.startsWith("--")) node.style.setProperty(prop, v);
                else node.style[prop] = v;
            }
        }
        else if (key === "dataset") Object.assign(node.dataset, value);
        else if (key === "on")
        {
            for (const [event, handler] of Object.entries(value)) node.addEventListener(event, handler);
        }
        else node.setAttribute(key, value === true ? "" : value);
    }
    for (const child of children.flat())
    {
        if (child === null || child === undefined || child === false) continue;
        node.appendChild(typeof child === "string" || typeof child === "number" ? document.createTextNode(String(child)) : child);
    }
    return node;
}

export function icon(name, extraClass = "")
{
    const i = document.createElement("i");
    i.className = `fa-solid ${name}${extraClass ? ` ${extraClass}` : ""}`;
    return i;
}

export function clear(node)
{
    while (node.firstChild) node.removeChild(node.firstChild);
    return node;
}

export function fixed(reading, digits = 0)
{
    return Number.isFinite(reading) ? reading.toFixed(digits) : "—";
}

/** Segmented control: returns the root element; call onChange(index). */
export function segmentedControl(options, activeIndex, onChange)
{
    const root = el("div", { class: "hmi-seg" });
    const buttons = options.map((option, index) =>
    {
        const button = el("button", { class: index === activeIndex ? "active" : "", type: "button" });
        if (option.icon) button.appendChild(icon(option.icon));
        button.appendChild(document.createTextNode(option.label));
        button.addEventListener("click", () =>
        {
            buttons.forEach((b, i) => b.classList.toggle("active", i === index));
            onChange(index);
        });
        root.appendChild(button);
        return button;
    });
    return root;
}

export function switchControl(enabled, onToggle)
{
    const control = el("button", { class: `hmi-switch${enabled ? " on" : ""}`, type: "button", "aria-pressed": String(!!enabled) });
    control.addEventListener("click", () =>
    {
        const on = !control.classList.contains("on");
        control.classList.toggle("on", on);
        control.setAttribute("aria-pressed", String(on));
        onToggle(on);
    });
    return control;
}
