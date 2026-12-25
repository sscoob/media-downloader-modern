/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"
#include "textparse.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QElapsedTimer>
#include <QHash>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPersistentModelIndex>
#include <QPixmapCache>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolTip>

#include <cmath>

namespace modern
{
namespace
{
	constexpr int gap       = 8 ; // space between cards
	constexpr int padding   = 14 ;
	constexpr int barHeight = 5 ;
	constexpr int maxLines  = 7 ;

	struct CardAction
	{
		enum Kind
		{
			Cancel,
			Open,
			Reveal,
			Retry,
			Remove
		} ;

		Kind kind ;
		QString iconName ;
		QString tooltip ;
		std::function< void( int ) > callback ;
	} ;

	QList< CardAction > actionButtonsFor( const QModelIndex& index,const RowCardActions& actions )
	{
		QList< CardAction > list ;

		const QString stateStr = index.data( StateRole ).toString() ;

		if( stateStr.isEmpty() ){

			return list ;
		}

		const RowState st = rowStateFromString( stateStr ) ;

		if( st == RowState::Running ){

			if( actions.cancel ){

				list.append( { CardAction::Cancel,"x",QObject::tr( "Cancel" ),actions.cancel } ) ;
			}

		}else if( st == RowState::Succeeded ){

			const bool hasFile = !index.data( FilePathRole ).toString().trimmed().isEmpty() ;

			if( hasFile && actions.open ){

				list.append( { CardAction::Open,"play",QObject::tr( "Open" ),actions.open } ) ;
			}

			if( hasFile && actions.reveal ){

				list.append( { CardAction::Reveal,"folder-open",QObject::tr( "Show in folder" ),actions.reveal } ) ;
			}

			if( actions.remove ){

				list.append( { CardAction::Remove,"trash-2",QObject::tr( "Remove" ),actions.remove } ) ;
			}

		}else if( st == RowState::Failed || st == RowState::Cancelled ){

			if( actions.retry ){

				list.append( { CardAction::Retry,"rotate-ccw",QObject::tr( "Retry" ),actions.retry } ) ;
			}

			if( actions.remove ){

				list.append( { CardAction::Remove,"trash-2",QObject::tr( "Remove" ),actions.remove } ) ;
			}

		}else if( st == RowState::NotStarted ){

			if( actions.remove ){

				list.append( { CardAction::Remove,"trash-2",QObject::tr( "Remove" ),actions.remove } ) ;
			}
		}

		return list ;
	}

	QList< QRectF > actionRects( const QRectF& cardRect,bool ltr,int count,bool hasStatusIcon )
	{
		QList< QRectF > rects ;

		if( count <= 0 ){

			return rects ;
		}

		constexpr qreal btnSize = 28.0 ;
		constexpr qreal btnGap  = 4.0 ;

		auto inner = cardRect.adjusted( padding,padding,-padding,-padding ) ;

		if( hasStatusIcon ){

			inner.adjust( ltr ? 0 : 28,0,ltr ? -28 : 0,0 ) ;
		}

		const qreal y = qMax( cardRect.top() + 6.0,inner.top() - 4.0 ) ;

		for( int i = 0 ; i < count ; i++ ){

			qreal x = 0 ;

			if( ltr ){

				x = inner.right() - ( count - i ) * btnSize - ( count - 1 - i ) * btnGap ;

			}else{

				x = inner.left() + ( count - 1 - i ) * ( btnSize + btnGap ) ;
			}

			rects.append( QRectF( x,y,btnSize,btnSize ) ) ;
		}

		return rects ;
	}

	qreal actionAreaWidth( int count )
	{
		if( count <= 0 ){

			return 0.0 ;
		}

		constexpr qreal btnSize = 28.0 ;
		constexpr qreal btnGap  = 4.0 ;

		return count * btnSize + ( count - 1 ) * btnGap + 8.0 ;
	}

	// Where one row is in each of its animations. Everything moves towards its target
	// on every tick, and the clock stops when there is nothing left to move.
	struct RowMotion
	{
		QPersistentModelIndex index ;
		qreal hover = 0 ;
		qreal percent = 0 ;
		qreal percentTarget = 0 ;
		qreal appear = 1 ;
		qreal pop = 1 ;
		bool running = false ;
		QString state ;
	} ;

	class RowClock : public QObject
	{
	public:
		RowClock( QTableWidget * t,QObject * parent ) : QObject( parent ),m_table( *t )
		{
			m_timer.setInterval( frameInterval() ) ;
			m_timer.setTimerType( Qt::PreciseTimer ) ;

			QObject::connect( &m_timer,&QTimer::timeout,this,[ this ](){ this->tick() ; } ) ;

			QObject::connect( t->model(),&QAbstractItemModel::rowsInserted,this,[ this ]( const QModelIndex&,int first,int last ){

				// Only what can be seen at once needs an entrance
				if( !motionEnabled() || !m_table.isVisible() || last - first > 30 ){

					return ;
				}

				for( int i = first ; i <= last ; i++ ){

					if( m_table.rowViewportPosition( i ) >= m_table.viewport()->height() ){

						break ;
					}
					if( !m_table.isRowHidden( i ) ){

						this->row( m_table.model()->index( i,0 ) ).appear = 0 ;
					}
				}

				this->start() ;
			} ) ;

			t->viewport()->setMouseTracking( true ) ;
			t->viewport()->installEventFilter( this ) ;
		}
		bool eventFilter( QObject *,QEvent * e ) override
		{
			if( e->type() == QEvent::MouseMove ){

				auto me = static_cast< QMouseEvent * >( e ) ;

				m_hoverPos = me->pos() ;

				this->setHover( m_table.indexAt( m_hoverPos ) ) ;

				if( m_hover.isValid() ){

					const auto r = m_table.visualRect( m_hover ) ;

					m_table.viewport()->update( 0,r.top(),m_table.viewport()->width(),r.height() ) ;
				}

			}else if( e->type() == QEvent::Leave || e->type() == QEvent::Hide ){

				m_hoverPos = QPoint( -1,-1 ) ;
				this->setHover( {} ) ;

			}else if( e->type() == QEvent::Show ){

				this->start() ;
			}

			return false ;
		}
		const RowMotion& update( const QModelIndex& index,const QString& state,qreal percent )
		{
			auto& m = this->row( index.sibling( index.row(),0 ) ) ;

			auto running = state == "Running" ;

			if( state != m.state ){

				if( m.state.isEmpty() ){

					// First time on screen
					m.percent = qMax( 0.0,percent ) ;

				}else if( !state.isEmpty() && motionEnabled() ){

					m.pop = 0 ;
				}

				m.state = state ;
			}

			m.running = running ;

			if( !running || percent < m.percentTarget || !motionEnabled() ){

				m.percent = qMax( 0.0,percent ) ;
			}

			m.percentTarget = qMax( 0.0,percent ) ;

			if( this->moving( m ) ){

				this->start() ;
			}

			return m ;
		}
		const RowMotion * find( const QModelIndex& index ) const
		{
			auto it = m_rows.find( index.sibling( index.row(),0 ) ) ;

			return it == m_rows.end() ? nullptr : &it.value() ;
		}
		qreal sweep() const
		{
			return motionEnabled() ? m_sweep : 0.35 ;
		}
		QPoint hoverPos() const
		{
			return m_hoverPos ;
		}
	private:
		RowMotion& row( const QModelIndex& index )
		{
			auto it = m_rows.find( index ) ;

			if( it == m_rows.end() ){

				RowMotion m ;

				m.index = index ;

				it = m_rows.insert( index,m ) ;
			}

			return it.value() ;
		}
		void setHover( const QModelIndex& index )
		{
			QPersistentModelIndex m( index.isValid() ? index.sibling( index.row(),0 ) : index ) ;

			if( m == m_hover ){

				return ;
			}

			m_hover = m ;

			if( m.isValid() ){

				this->row( m ) ;
			}

			this->start() ;
		}
		bool moving( const RowMotion& m ) const
		{
			return  ( m.running && motionEnabled() && m.percentTarget < 100.0 ) ||
				m.appear < 1 ||
				m.pop < 1 ||
				qAbs( m.percent - m.percentTarget ) > 0.05 ||
				qAbs( m.hover - ( m.index == m_hover ? 1 : 0 ) ) > 0.01 ;
		}
		void start()
		{
			if( !m_timer.isActive() && m_table.isVisible() &&
			    ( !m_table.window() || !m_table.window()->isMinimized() ) ){

				m_elapsed.start() ;
				m_timer.start() ;
			}
		}
		void tick()
		{
			auto ms = qMin< qreal >( 50,m_elapsed.restart() ) ;

			m_sweep = std::fmod( m_sweep + ms / 1400,1.0 ) ;

			auto glide = [ ms ]( qreal& value,qreal target,qreal speed ){

				value += ( target - value ) * ( motionEnabled() ? 1 - std::exp( -ms / speed ) : 1 ) ;
			} ;

			auto again = false ;
			auto width = m_table.viewport()->width() ;
			auto area  = m_table.viewport()->rect() ;

			if( m_table.window() && m_table.window()->isMinimized() ){

				// The next paint event starts it again
				m_timer.stop() ;

				return ;
			}

			for( auto it = m_rows.begin() ; it != m_rows.end() ; ){

				auto& m = it.value() ;

				auto r = m.index.isValid() ? m_table.visualRect( m.index ) : QRect() ;

				// Rows out of sight do not move, they start fresh when they are painted again
				if( r.bottom() < area.top() || r.top() > area.bottom() || r.isEmpty() ){

					it = m_rows.erase( it ) ;

					continue ;
				}

				if( this->moving( m ) ){

					again = true ;

					glide( m.hover,m.index == m_hover ? 1 : 0,55 ) ;
					glide( m.percent,m.percentTarget,140 ) ;

					m.appear = motionEnabled() ? qMin( 1.0,m.appear + ms / 240 ) : 1.0 ;
					m.pop    = motionEnabled() ? qMin( 1.0,m.pop + ms / 320 ) : 1.0 ;

					m_table.viewport()->update( 0,r.top(),width,r.height() ) ;
				}

				++it ;
			}

			if( !again || !m_table.isVisible() ){

				m_timer.stop() ;
			}
		}
		QTableWidget& m_table ;
		QTimer m_timer ;
		QElapsedTimer m_elapsed ;
		qreal m_sweep = 0 ;
		QPoint m_hoverPos = QPoint( -1,-1 ) ;
		QPersistentModelIndex m_hover ;
		QHash< QPersistentModelIndex,RowMotion > m_rows ;
	} ;

	qreal outCubic( qreal e )
	{
		return 1 - std::pow( 1 - e,3 ) ;
	}

	qreal outBack( qreal e )
	{
		return 1 + 2.7 * std::pow( e - 1,3 ) + 1.7 * std::pow( e - 1,2 ) ;
	}

	class RowDelegate : public QStyledItemDelegate
	{
	public:
		RowDelegate( QTableWidget * t,const RowCardActions& actions ) :
			QStyledItemDelegate( t ),m_clock( new RowClock( t,this ) ),m_actions( actions )
		{
		}
		QSize sizeHint( const QStyleOptionViewItem& o,const QModelIndex& index ) const override
		{
			auto r = parseRowText( index.data().toString(),index.data( TitleRole ).toString() ) ;

			auto lines = qMin( maxLines,static_cast< int >( r.details.size() ) ) ;

			auto h = QFontMetrics( this->titleFont( this->font( o ) ) ).height() + 4 ;

			h += lines * ( QFontMetrics( this->font( o ) ).height() + 3 ) ;

			h += 2 * padding + gap + barHeight + 5 ;

			auto hint = index.data( Qt::SizeHintRole ).toSize().height() ;

			return { 100,qMax( qMax( 100,hint ),h ) } ;
		}
		bool helpEvent( QHelpEvent * e,QAbstractItemView * view,const QStyleOptionViewItem& o,const QModelIndex& index ) override
		{
			if( e && e->type() == QEvent::ToolTip && index.column() == 1 ){

				const auto buttons = actionButtonsFor( index,m_actions ) ;

				if( !buttons.isEmpty() ){

					const auto st = rowStateFromString( index.data( StateRole ).toString() ) ;
					const bool hasStatusIcon = ( st == RowState::Running || st == RowState::Succeeded ||
								     st == RowState::Failed || st == RowState::Cancelled ) ;
					const auto cardRect = QRectF( o.rect ).adjusted( 0.5,gap / 2.0,-0.5,-gap / 2.0 ) ;
					const auto rects = actionRects( cardRect,o.direction == Qt::LeftToRight,buttons.size(),hasStatusIcon ) ;

					for( int i = 0 ; i < rects.size() ; i++ ){

						if( rects[ i ].contains( e->pos() ) ){

							QToolTip::showText( e->globalPos(),buttons[ i ].tooltip,view ) ;

							return true ;
						}
					}
				}
			}

			return QStyledItemDelegate::helpEvent( e,view,o,index ) ;
		}
		bool editorEvent( QEvent * e,QAbstractItemModel * model,const QStyleOptionViewItem& o,const QModelIndex& index ) override
		{
			if( e->type() == QEvent::MouseButtonPress ){

				m_pressedBtn = -1 ;
				m_pressedIndex = QPersistentModelIndex() ;
			}

			if( index.column() != 1 ){

				return QStyledItemDelegate::editorEvent( e,model,o,index ) ;
			}

			const auto buttons = actionButtonsFor( index,m_actions ) ;

			if( buttons.isEmpty() ){

				return QStyledItemDelegate::editorEvent( e,model,o,index ) ;
			}

			const auto st = rowStateFromString( index.data( StateRole ).toString() ) ;
			const bool hasStatusIcon = ( st == RowState::Running || st == RowState::Succeeded ||
						     st == RowState::Failed || st == RowState::Cancelled ) ;
			const auto cardRect = QRectF( o.rect ).adjusted( 0.5,gap / 2.0,-0.5,-gap / 2.0 ) ;
			const auto rects = actionRects( cardRect,o.direction == Qt::LeftToRight,buttons.size(),hasStatusIcon ) ;

			auto hitButton = [ & ]( const QPointF& pos ){

				for( int i = 0 ; i < rects.size() ; i++ ){

					if( rects[ i ].contains( pos ) ){

						return i ;
					}
				}

				return -1 ;
			} ;

			if( e->type() == QEvent::MouseMove ){

				auto me = static_cast< QMouseEvent * >( e ) ;
				const int hit = hitButton( me->pos() ) ;

				if( o.widget ){

					auto w = const_cast< QWidget * >( o.widget ) ;

					if( hit >= 0 ){

						w->setCursor( Qt::PointingHandCursor ) ;
#if QT_VERSION >= QT_VERSION_CHECK( 6,0,0 )
						const auto gpos = me->globalPosition().toPoint() ;
#else
						const auto gpos = me->globalPos() ;
#endif
						QToolTip::showText( gpos,buttons[ hit ].tooltip,w ) ;

					}else{

						w->unsetCursor() ;
					}
				}

			}else if( e->type() == QEvent::MouseButtonPress ){

				auto me = static_cast< QMouseEvent * >( e ) ;

				if( me->button() == Qt::LeftButton ){

					const int hit = hitButton( me->pos() ) ;

					const auto motion = m_clock->find( index ) ;
					if( hit >= 0 && ( ( o.state & QStyle::State_Selected ) || ( motion && motion->hover > 0.01 ) ) ){

						m_pressedIndex = QPersistentModelIndex( index.sibling( index.row(),0 ) ) ;
						m_pressedBtn = hit ;
						m_pressedAction = buttons[ hit ].kind ;

						return true ;
					}
				}

			}else if( e->type() == QEvent::MouseButtonRelease ){

				auto me = static_cast< QMouseEvent * >( e ) ;

				if( me->button() == Qt::LeftButton && m_pressedBtn >= 0 ){

					const int btn = m_pressedBtn ;
					const QPersistentModelIndex pressed = m_pressedIndex ;

					m_pressedBtn = -1 ;
					m_pressedIndex = QPersistentModelIndex() ;

					if( pressed == index.sibling( index.row(),0 ) &&
					    btn < rects.size() &&
					    buttons[ btn ].kind == m_pressedAction &&
					    rects[ btn ].contains( me->pos() ) &&
					    buttons[ btn ].callback ){

						buttons[ btn ].callback( index.row() ) ;
					}

					return true ;
				}

			}else if( e->type() == QEvent::MouseButtonDblClick ){

				auto me = static_cast< QMouseEvent * >( e ) ;

				if( me->button() == Qt::LeftButton && hitButton( me->pos() ) >= 0 ){

					return true ;
				}
			}

			return QStyledItemDelegate::editorEvent( e,model,o,index ) ;
		}
		void paint( QPainter * p,const QStyleOptionViewItem& o,const QModelIndex& index ) const override
		{
			const auto& t = tokens() ;

			auto selected = this->isSelected( o,index ) ;

			auto rect = QRectF( o.rect ).adjusted( 0.5,gap / 2.0,-0.5,-gap / 2.0 ) ;

			p->save() ;

			p->setRenderHint( QPainter::Antialiasing ) ;

			// One card over both columns: draw it wider than the cell and clip
			auto card  = rect ;
			auto first = index.column() == 0 ;

			if( ( o.direction == Qt::LeftToRight ) == first ){

				card.setRight( card.right() + 40 ) ;
			}else{
				card.setLeft( card.left() - 40 ) ;
			}

			p->setClipRect( o.rect ) ;

			// Covers the selection the view painted into the gap between cards
			p->fillRect( o.rect,t.window ) ;

			auto motion = m_clock->find( index ) ;

			auto hover = motion ? motion->hover : 0 ;

			if( motion && motion->appear < 1 ){

				auto v = outCubic( motion->appear ) ;

				p->setOpacity( v ) ;
				p->translate( 0,( 1 - v ) * 14 ) ;
			}

			const RowState cardState = rowStateFromString( index.sibling( index.row(),1 ).data( StateRole ).toString() ) ;
			QColor cardBorder = selected ? t.accent : blend( t.border,t.muted,0.45 * hover ) ;
			QColor cardBg = blend( selected ? t.field : t.surface,t.field,hover ) ;

			if( cardState == RowState::Running ){

				cardBg = blend( cardBg,t.accent,t.dark ? 0.045 : 0.03 ) ;
				if( !selected ){

					cardBorder = blend( cardBorder,t.accent,0.30 + 0.15 * hover ) ;
				}
			}else if( cardState == RowState::Failed && !selected ){

				cardBorder = blend( cardBorder,t.danger,0.35 + 0.15 * hover ) ;
			}

			p->setPen( QPen( cardBorder,1 ) ) ;
			p->setBrush( cardBg ) ;
			p->drawRoundedRect( card,12,12 ) ;

			if( t.dark ){

				p->setPen( QPen( QColor( 255,255,255,selected ? 20 : ( hover > 0.1 ? 16 : 10 ) ),1 ) ) ;
				p->drawLine( QPointF( card.left() + 12,card.top() + 1.0 ),
					     QPointF( card.right() - 12,card.top() + 1.0 ) ) ;
			}

			// Sleek vertical state accent bar on the leading edge of active/finished/failed cards
			if( first && ( cardState == RowState::Running || cardState == RowState::Succeeded || cardState == RowState::Failed ) ){

				const QColor stripe = cardState == RowState::Running ? t.accent
						    : cardState == RowState::Succeeded ? t.success
						    : t.danger ;
				const bool ltrCard = o.direction == Qt::LeftToRight ;
				const qreal sx = ltrCard ? ( card.left() + 4.5 ) : ( card.right() - 7.5 ) ;
				p->setPen( Qt::NoPen ) ;
				p->setBrush( stripe ) ;
				p->drawRoundedRect( QRectF( sx,card.top() + 12.0,3.0,qMax< qreal >( 12.0,card.height() - 24.0 ) ),1.5,1.5 ) ;
			}

			if( !first ){

				this->paintText( p,o,index,rect,selected ) ;
			}

			p->restore() ;
		}
	private:
		QFont font( const QStyleOptionViewItem& o ) const
		{
			return o.widget ? o.font.resolve( o.widget->font() ) : o.font ;
		}
		QFont titleFont( QFont f ) const
		{
			if( f.pointSizeF() > 0 ){

				f.setPointSizeF( f.pointSizeF() + 0.75 ) ;

			}else if( f.pixelSize() > 0 ){

				f.setPixelSize( f.pixelSize() + 1 ) ;
			}

			f.setWeight( QFont::DemiBold ) ;

			return f ;
		}
		bool isSelected( const QStyleOptionViewItem& o,const QModelIndex& index ) const
		{
			auto view = qobject_cast< const QAbstractItemView * >( o.widget ) ;

			return view && view->selectionModel() && view->selectionModel()->isSelected( index.sibling( index.row(),1 ) ) ;
		}
		void paintText( QPainter * p,const QStyleOptionViewItem& o,const QModelIndex& index,const QRectF& rect,bool selected ) const
		{
			const auto& t = tokens() ;

			const auto state = index.data( StateRole ).toString() ;
			const auto st    = rowStateFromString( state ) ;
			const auto r     = parseRowText( index.data().toString(),index.data( TitleRole ).toString() ) ;

			const bool running = st == RowState::Running ;
			const bool ok      = st == RowState::Succeeded ;
			const bool failed  = st == RowState::Failed ;
			const bool stopped = st == RowState::Cancelled ;
			const bool ltr     = o.direction == Qt::LeftToRight ;

			auto inner = rect.adjusted( padding,padding,-padding,-padding ) ;

			const auto& motion = m_clock->update( index,state,r.percent ) ;

			const bool hasStatusIcon = ok || failed || stopped || running ;

			if( hasStatusIcon ){

				auto name  = ok ? "circle-check" : failed ? "circle-alert" : stopped ? "circle-x" : "download" ;
				auto color = ok ? t.success : failed ? t.danger : stopped ? t.muted : t.accent ;

				QPointF center( ( ltr ? inner.right() - 18 : inner.left() ) + 9,inner.top() + 9 ) ;

				p->save() ;
				p->setRenderHint( QPainter::SmoothPixmapTransform ) ;
				p->translate( center ) ;

				if( motion.pop < 1 ){

					auto v = outBack( motion.pop ) ;

					p->scale( v,v ) ;
				}

				p->drawPixmap( QPointF( -9,-9 ),pixmap( name,color,18 ) ) ;
				p->restore() ;

				inner.adjust( ltr ? 0 : 28,0,ltr ? -28 : 0,0 ) ;
			}

			const qreal actionAlpha = selected ? 1.0 : motion.hover ;
			const auto buttons = actionAlpha > 0.01 ? actionButtonsFor( index,m_actions ) : QList< CardAction >() ;
			const qreal reservedActions = actionAreaWidth( buttons.size() ) ;

			auto align = Qt::AlignVCenter | QStyle::visualAlignment( o.direction,Qt::AlignLeft ) | Qt::TextSingleLine | Qt::TextDontClip ;

			auto y = inner.top() ;

			auto draw = [ & ]( const QFontMetricsF& m,const QString& text,qreal extra ){

				QRectF line( inner.left(),y,inner.width(),m.height() ) ;

				p->drawText( line,static_cast< int >( align ),m.elidedText( text,Qt::ElideRight,inner.width() ) ) ;

				y += m.height() + extra ;
			} ;

			auto base = this->font( o ) ;
			auto font = this->titleFont( base ) ;

			p->setFont( font ) ;
			p->setPen( t.text ) ;

			const QFontMetricsF titleFm( p->font(),p->device() ) ;
			const QFontMetricsF metricFm( base,p->device() ) ;

			const qreal headerAvail = qMax< qreal >( 0.0,inner.width() - reservedActions ) ;
			const qreal headerLeft  = ltr ? inner.left() : inner.left() + reservedActions ;

			if( running && !r.metric.isEmpty() && headerAvail > 60.0 ){

				const qreal metricW = qMin( headerAvail * 0.45,metricFm.boundingRect( r.metric ).width() + 2.0 ) ;
				const qreal titleW  = qMax< qreal >( 0.0,headerAvail - metricW - 10.0 ) ;

				const QRectF titleRect( ltr ? headerLeft : headerLeft + metricW + 10.0,y,titleW,titleFm.height() ) ;
				p->drawText( titleRect,static_cast< int >( align ),titleFm.elidedText( r.title,Qt::ElideRight,titleW ) ) ;

				p->setFont( base ) ;
				p->setPen( t.muted ) ;

				const auto metricAlign = Qt::AlignVCenter | QStyle::visualAlignment( o.direction,Qt::AlignRight ) | Qt::TextSingleLine | Qt::TextDontClip ;
				const QRectF metricRect( ltr ? headerLeft + titleW + 10.0 : headerLeft,y,metricW,titleFm.height() ) ;
				p->drawText( metricRect,static_cast< int >( metricAlign ),metricFm.elidedText( r.metric,Qt::ElideRight,metricW ) ) ;

				y += titleFm.height() + 4 ;

			}else{

				const QRectF titleRect( headerLeft,y,headerAvail,titleFm.height() ) ;
				p->drawText( titleRect,static_cast< int >( align ),titleFm.elidedText( r.title,Qt::ElideRight,headerAvail ) ) ;

				y += titleFm.height() + 4 ;
			}

			if( !buttons.isEmpty() && actionAlpha > 0.01 ){

				const auto rects = actionRects( rect,ltr,buttons.size(),hasStatusIcon ) ;

				for( int i = 0 ; i < buttons.size() && i < rects.size() ; i++ ){

					const QRectF br = rects[ i ] ;
					const bool hoveredBtn = br.contains( m_clock->hoverPos() ) ;
					const bool destructive = ( buttons[ i ].kind == CardAction::Cancel || buttons[ i ].kind == CardAction::Remove ) ;
					const QColor iconColor = ( hoveredBtn && destructive ) ? t.danger : t.text ;

					p->save() ;
					p->setOpacity( p->opacity() * actionAlpha ) ;
					p->setPen( QPen( hoveredBtn ? t.muted : t.border,1 ) ) ;
					p->setBrush( hoveredBtn ? t.hover : t.field ) ;
					p->drawRoundedRect( br,8,8 ) ;
					p->setRenderHint( QPainter::SmoothPixmapTransform ) ;
					p->drawPixmap( QPointF( br.center().x() - 7.5,br.center().y() - 7.5 ),
						       pixmap( buttons[ i ].iconName,iconColor,15 ) ) ;
					p->restore() ;
				}
			}

			p->setFont( base ) ;
			p->setPen( failed ? t.danger : t.muted ) ;

			// Not o.font: the painter fills in what that one leaves open, like its size
			QFontMetricsF small( p->font(),p->device() ) ;

			// The newest information is at the end
			auto skip = qMax( 0,static_cast< int >( r.details.size() ) - maxLines ) ;

			for( int i = skip ; i < r.details.size() ; i++ ){

				draw( small,r.details[ i ],3 ) ;
			}

			if( running ){

				QRectF full( inner.left(),rect.bottom() - padding + 1,inner.width(),barHeight ) ;

				// No numbers yet: something moves, so that it does not look stuck
				auto percent = r.percent > 0 ? qMax( 0.5,motion.percent ) : -1 ;

				paintProgress( *p,full,percent,m_clock->sweep(),ltr ) ;
			}
		}
		RowClock * m_clock ;
		RowCardActions m_actions ;
		mutable QPersistentModelIndex m_pressedIndex ;
		mutable int m_pressedBtn = -1 ;
		CardAction::Kind m_pressedAction = CardAction::Open ;
	} ;

	// The other tables: one rounded row that lights up under the mouse
	class PlainDelegate : public QStyledItemDelegate
	{
	public:
		PlainDelegate( QTableWidget * t,bool leading ) :
			QStyledItemDelegate( t ),m_clock( new RowClock( t,this ) ),m_leading( leading )
		{
		}
		void paint( QPainter * p,const QStyleOptionViewItem& o,const QModelIndex& index ) const override
		{
			const auto& t = tokens() ;

			auto view    = qobject_cast< const QAbstractItemView * >( o.widget ) ;
			auto columns = index.model()->columnCount() ;
			auto last    = index.sibling( index.row(),columns - 1 ) ;

			auto selected = view && view->selectionModel() && view->selectionModel()->isSelected( last ) ;

			auto motion = m_clock->find( index ) ;
			auto hover  = motion ? motion->hover : 0.0 ;

			p->save() ;
			p->setClipRect( o.rect ) ;
			p->setRenderHint( QPainter::Antialiasing ) ;

			if( motion && motion->appear < 1 ){

				auto v = outCubic( motion->appear ) ;

				p->setOpacity( v ) ;
				p->translate( 0,( 1 - v ) * 8 ) ;
			}

			if( selected || hover > 0 ){

				auto r = QRectF( o.rect ).adjusted( 0,2,0,-2 ) ;

				auto ltr = o.direction == Qt::LeftToRight ;

				// The ends are round, the cells in between are not
				if( index.column() > 0 ){

					r.adjust( ltr ? -20 : 0,0,ltr ? 0 : 20,0 ) ;
				}

				if( index.column() < columns - 1 ){

					r.adjust( ltr ? 0 : -20,0,ltr ? 20 : 0,0 ) ;
				}

				auto color = t.hover ;

				color.setAlphaF( selected ? 1.0 : 0.55 * hover ) ;

				p->setPen( Qt::NoPen ) ;
				p->setBrush( color ) ;
				p->drawRoundedRect( r,10,10 ) ;
			}

			auto option = this->padded( o ) ;

			option.state &= ~( QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus ) ;

			QStyledItemDelegate::paint( p,option,index ) ;

			p->restore() ;
		}
		QSize sizeHint( const QStyleOptionViewItem& o,const QModelIndex& index ) const override
		{
			return QStyledItemDelegate::sizeHint( this->padded( o ),index ) + QSize( 16,14 ) ;
		}
	protected:
		void initStyleOption( QStyleOptionViewItem * o,const QModelIndex& index ) const override
		{
			QStyledItemDelegate::initStyleOption( o,index ) ;

			if( o->widget ){

				// What is painted, else the rows are too low for their text
				o->font        = o->font.resolve( o->widget->font() ) ;
				o->fontMetrics = QFontMetrics( o->font ) ;
			}

			// File names read better lined up than centered
			if( m_leading && index.column() == 1 ){

				o->displayAlignment = Qt::AlignLeading | Qt::AlignVCenter ;
				o->textElideMode    = Qt::ElideMiddle ;
			}
		}
	private:
		// Text wraps at the same width when it is measured and when it is painted
		QStyleOptionViewItem padded( QStyleOptionViewItem o ) const
		{
			o.rect.adjust( 8,0,-8,0 ) ;

			return o ;
		}
		RowClock * m_clock ;
		bool m_leading ;
	} ;
}

void installPlainRows( QTableWidget * t,bool leading )
{
	t->setProperty( "modern","cards" ) ;
	t->setItemDelegate( new PlainDelegate( t,leading ) ) ;
	t->style()->unpolish( t ) ;
	t->style()->polish( t ) ;

	QObject::connect( t,&QTableWidget::itemSelectionChanged,t,[ t ](){ t->viewport()->update() ; } ) ;
}

void installRowDelegate( QTableWidget * t )
{
	installRowDelegate( t,RowCardActions{} ) ;
}

void installRowDelegate( QTableWidget * t,const RowCardActions& actions )
{
	t->setProperty( "modern","cards" ) ;
	t->setItemDelegate( new RowDelegate( t,actions ) ) ;

	t->horizontalHeader()->hide() ;
	t->verticalHeader()->setMinimumSectionSize( 60 ) ;
	t->setWordWrap( false ) ;
	t->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff ) ;

	// A state change repaints only its own cell, the card covers both
	QObject::connect( t,&QTableWidget::itemSelectionChanged,t,[ t ](){ t->viewport()->update() ; } ) ;
}

QPixmap placeholder( const QString& iconName,int width,int height,const QColor& color )
{
	auto scale = qApp ? qMax( 1.0,qApp->devicePixelRatio() ) : 1.0 ;
	const auto& bg = tokens().hover ;

	const QString key = QStringLiteral( "modern_ph_%1_%2x%3_%4_%5_%6" )
				    .arg( iconName )
				    .arg( width )
				    .arg( height )
				    .arg( color.name( QColor::HexArgb ) )
				    .arg( bg.name( QColor::HexArgb ) )
				    .arg( scale,0,'f',2 ) ;

	QPixmap m ;

	if( QPixmapCache::find( key,&m ) ){

		return m ;
	}

	m = QPixmap( QSize( qRound( width * scale ),qRound( height * scale ) ) ) ;

	m.setDevicePixelRatio( scale ) ;
	m.fill( Qt::transparent ) ;

	QPainter p( &m ) ;

	p.setRenderHint( QPainter::Antialiasing ) ;
	p.setPen( Qt::NoPen ) ;
	p.setBrush( bg ) ;
	p.drawRoundedRect( QRectF( 0,0,width,height ),8,8 ) ;

	auto size = qMin( 28,height / 2 ) ;

	p.drawPixmap( ( width - size ) / 2,( height - size ) / 2,pixmap( iconName,color,size ) ) ;

	QPixmapCache::insert( key,m ) ;

	return m ;
}

QPixmap coverThumbnail( const QPixmap& e,int width,int height )
{
	if( e.isNull() ){

		return e ;
	}

	auto scale = qApp ? qMax( 1.0,qApp->devicePixelRatio() ) : 1.0 ;

	QSize size( qRound( width * scale ),qRound( height * scale ) ) ;

	auto m = e.scaled( size,Qt::KeepAspectRatioByExpanding,Qt::SmoothTransformation ) ;

	m = m.copy( ( m.width() - size.width() ) / 2,( m.height() - size.height() ) / 2,size.width(),size.height() ) ;

	m.setDevicePixelRatio( scale ) ;

	return m ;
}

QPixmap roundedThumbnail( const QPixmap& e )
{
	if( e.isNull() ){

		return e ;
	}

	QPixmap m( e.size() ) ;

	m.setDevicePixelRatio( e.devicePixelRatio() ) ;
	m.fill( Qt::transparent ) ;

	QPainter p( &m ) ;

	p.setRenderHint( QPainter::Antialiasing ) ;

	QPainterPath path ;

	path.addRoundedRect( QRectF( QPointF(),QSizeF( e.size() ) / e.devicePixelRatio() ),8,8 ) ;

	p.setClipPath( path ) ;
	p.drawPixmap( 0,0,e ) ;

	return m ;
}
}
