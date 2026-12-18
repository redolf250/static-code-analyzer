import { useState, useEffect } from 'react'; // @expect UNUSED_IMPORT
import { Item } from './item';
import styles from './list.module.css'; // @expect UNUSED_IMPORT

export function List({ items, onPick }) {
  const [selected, setSelected] = useState(null);
  const [filter, setFilter] = useState(''); // @expect UNUSED_VARIABLE
  const visible = items.filter((i) => i.name.includes(filter));
  const count = visible.length; // @expect UNUSED_VARIABLE

  return (
    <ul>
      {visible.map((item) => (
        <Item
          key={item.id}
          item={item}
          active={item === selected}
          onClick={() => {
            setSelected(item);
            onPick(item);
          }}
        />
      ))}
    </ul>
  );
}

export function Badge({ label, tone }) {
  const className = tone === 'warn' ? 'badge badge-warn' : 'badge';
  const title = label.toUpperCase();
  return <span className={className}>{title}</span>;
}

export function Empty({ message }) {
  const text = message || 'Nothing to show';
  return <p>{text}</p>;
}
