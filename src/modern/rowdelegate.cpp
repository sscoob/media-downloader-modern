/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"

#include <QAbstractItemView>
#include <QElapsedTimer>
#include <QHash>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPersistentModelIndex>
#include <QRegularExpression>
#include <QStyledItemDelegate>
#include <QTimer>

#include <cmath>

namespace modern
{
namespace
{
	constexpr int gap       = 8 ; // space between cards
	constexpr int padding   = 14 ;
	constexpr int barHeight = 5 ;
	constexpr int maxLines  = 7 ;

	struct Row
	{
		QString title ;
		QStringList details ;
		double percent = -1 ;
	} ;

	Row parse( const QString& text,const QString& title )
	{
		static const QRegularExpression percent( "(\\d{1,3}(?:\\.\\d+)?)\\s*%" ) ;

		Row r ;

		r.title = title ;

		const auto lines = text.split( '\n' ) ;

		for( const auto& it : lines ){

			auto line = it.trimmed() ;

			if( line.isEmpty() || line == title ){

				continue ;
			}

			// A percent sign in a title or filename is not a progress report
			auto isFileLine = line.startsWith( "[download] Destination:" ) ||
					  line.startsWith( "Destination:" ) ||
					  line.startsWith( "[Merger]" ) ||
					  line.startsWith( "[ExtractAudio]" ) ||
					  line.contains( "has already been downloaded" ) ;

			if( !isFileLine ){

				auto m = percent.match( line ) ;

				if( m.hasMatch() ){

					r.percent = qBound( 0.0,m.captured( 1 ).toDouble(),100.0 ) ;
				}
			}

			r.details.append( line ) ;
		}

		if( r.title.isEmpty() && !r.details.isEmpty() ){

			r.title = r.details.takeLast() ;
		}

		return r ;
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
		RowClock( QTableWidget * t ) : QObject( t ),m_table( *t )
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

					this->row( m_table.model()->index( i,0 ) ).appear = 0 ;
				}

				this->start() ;
			} ) ;

			t->viewport()->setMouseTracking( true ) ;
			t->viewport()->installEventFilter( this ) ;
		}
		bool eventFilter( QObject *,QEvent * e ) override
		{
			if( e->type() == QEvent::MouseMove ){

				this->setHover( m_table.indexAt( static_cast< QMouseEvent * >( e )->pos() ) ) ;

			}else if( e->type() == QEvent::Leave || e->type() == QEvent::Hide ){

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
			return  ( m.running && motionEnabled() ) ||
				m.appear < 1 ||
				m.pop < 1 ||
				qAbs( m.percent - m.percentTarget ) > 0.05 ||
				qAbs( m.hover - ( m.index == m_hover ? 1 : 0 ) ) > 0.01 ;
		}
		void start()
		{
			if( !m_timer.isActive() && m_table.isVisible() ){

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

			if( m_table.window()->isMinimized() ){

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
		RowDelegate( QTableWidget * t ) : QStyledItemDelegate( t ),m_clock( new RowClock( t ) )
		{
		}
		QSize sizeHint( const QStyleOptionViewItem& o,const QModelIndex& index ) const override
		{
			auto r = parse( index.data().toString(),index.data( TitleRole ).toString() ) ;

			auto lines = qMin( maxLines,static_cast< int >( r.details.size() ) ) ;

			auto h = QFontMetrics( this->titleFont( this->font( o ) ) ).height() + 4 ;

			h += lines * ( QFontMetrics( this->font( o ) ).height() + 3 ) ;

			h += 2 * padding + gap + barHeight + 5 ;

			auto hint = index.data( Qt::SizeHintRole ).toSize().height() ;

			return { 100,qMax( qMax( 100,hint ),h ) } ;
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

			p->setPen( QPen( selected ? t.accent : blend( t.border,t.muted,0.4 * hover ),1 ) ) ;
			p->setBrush( blend( selected ? t.field : t.surface,t.field,hover ) ) ;
			p->drawRoundedRect( card,12,12 ) ;

			if( !first ){

				this->paintText( p,o,index,rect ) ;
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
			f.setPointSizeF( f.pointSizeF() + 0.75 ) ;
			f.setWeight( QFont::DemiBold ) ;

			return f ;
		}
		bool isSelected( const QStyleOptionViewItem& o,const QModelIndex& index ) const
		{
			auto view = qobject_cast< const QAbstractItemView * >( o.widget ) ;

			return view && view->selectionModel() && view->selectionModel()->isSelected( index.sibling( index.row(),1 ) ) ;
		}
		void paintText( QPainter * p,const QStyleOptionViewItem& o,const QModelIndex& index,const QRectF& rect ) const
		{
			const auto& t = tokens() ;

			auto state = index.data( StateRole ).toString() ;
			auto r     = parse( index.data().toString(),index.data( TitleRole ).toString() ) ;

			auto running = state == "Running" ;
			auto ok      = state == "FinishedWithSuccess" ;
			auto failed  = state == "FinishedWithError" ;
			auto stopped = state == "FinishedCancelled" ;
			auto ltr     = o.direction == Qt::LeftToRight ;

			auto inner = rect.adjusted( padding,padding,-padding,-padding ) ;

			const auto& motion = m_clock->update( index,state,r.percent ) ;

			if( ok || failed || stopped || running ){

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

				p->drawPixmap( QPointF( -9,-9 ),this->cached( name,color ) ) ;
				p->restore() ;

				inner.adjust( ltr ? 0 : 28,0,ltr ? -28 : 0,0 ) ;
			}

			auto align = Qt::AlignVCenter | QStyle::visualAlignment( o.direction,Qt::AlignLeft ) | Qt::TextSingleLine | Qt::TextDontClip ;

			auto y = inner.top() ;

			auto draw = [ & ]( const QFontMetricsF& m,const QString& text,qreal extra ){

				QRectF line( inner.left(),y,inner.width(),m.height() ) ;

				p->drawText( line,static_cast< int >( align ),m.elidedText( text,Qt::ElideRight,inner.width() ) ) ;

				y += m.height() + extra ;
			} ;

			auto font = this->titleFont( o.font ) ;

			p->setFont( font ) ;
			p->setPen( t.text ) ;

			draw( QFontMetricsF( p->font(),p->device() ),r.title,4 ) ;

			p->setFont( o.font ) ;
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
		const QPixmap& cached( const QString& name,const QColor& color ) const
		{
			auto scale = qApp ? qMax( 1.0,qApp->devicePixelRatio() ) : 1.0 ;
			auto key = name + color.name() + "@" + QString::number( scale ) ;

			auto& m = m_icons[ key ] ;

			if( m.isNull() ){

				m = pixmap( name,color,18 ) ;
			}

			return m ;
		}
		mutable QHash< QString,QPixmap > m_icons ;
		RowClock * m_clock ;
	} ;

	// The other tables: one rounded row that lights up under the mouse
	class PlainDelegate : public QStyledItemDelegate
	{
	public:
		PlainDelegate( QTableWidget * t,bool leading ) :
			QStyledItemDelegate( t ),m_clock( new RowClock( t ) ),m_leading( leading )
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
	t->setProperty( "modern","cards" ) ;
	t->setItemDelegate( new RowDelegate( t ) ) ;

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

	QPixmap m( QSize( qRound( width * scale ),qRound( height * scale ) ) ) ;

	m.setDevicePixelRatio( scale ) ;
	m.fill( Qt::transparent ) ;

	QPainter p( &m ) ;

	p.setRenderHint( QPainter::Antialiasing ) ;
	p.setPen( Qt::NoPen ) ;
	p.setBrush( tokens().hover ) ;
	p.drawRoundedRect( QRectF( 0,0,width,height ),8,8 ) ;

	auto size = qMin( 28,height / 2 ) ;

	p.drawPixmap( ( width - size ) / 2,( height - size ) / 2,pixmap( iconName,color,size ) ) ;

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
